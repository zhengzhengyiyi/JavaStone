#include "server/IntegratedServer.h"
#include "server/IntegratedServerInternal.h"
#include "server/IntegratedServerInternal.h"
#include "entity/EntityType.h"
#include "entity/HorseEntity.h"
#include "util/text/TextPackage.h"
#include "entity/EndCrystalEntity.h"
#include "entity/ItemFrameEntity.h"
#include "entity/FireballEntity.h"
#include "entity/ArrowEntity.h"
#include "entity/ItemEntity.h"
#include "inventory/ItemRegistry.h"
#include "enchantment/Enchantment.h"
#include "item/Item.h"
#include "item/FoodItem.h"
#include "item/PotionBrewing.h"
#include "util/Logger.h"
#include "server/command/LocateCommand.h"
#include "server/command/BlockNames.h"
#include "block/BlockClass.h"
#include "network/PacketByteBuf.h"
#include "network/packet/ChunkDataS2CPacket.h"
#include "network/packet/BlockUpdateS2CPacket.h"
#include "network/packet/EntityDamageS2CPacket.h"
#include "network/packet/EntityVelocityS2CPacket.h"
#include "network/packet/EntityDespawnS2CPacket.h"
#include "network/packet/ContainerSlotUpdateS2CPacket.h"
#include "network/packet/ContainerPropertyUpdateS2CPacket.h"
#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/packet/TeleportEntityS2CPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/PlayerInteractItemC2SPacket.h"
#include "network/packet/UpdateHealthS2CPacket.h"
#include "network/packet/DroppedItemSpawnS2CPacket.h"
#include "network/packet/DimensionChangeS2CPacket.h"
#include "network/packet/BossBarS2CPacket.h"
#include "network/packet/OpenChestS2CPacket.h"
#include "network/packet/OpenCraftingTableS2CPacket.h"
#include "network/packet/OpenEnchantingTableS2CPacket.h"
#include "network/packet/OpenWrittenBookS2CPacket.h"
#include "network/packet/CooldownUpdateS2CPacket.h"
#include "network/packet/CraftingResultS2CPacket.h"
#include "network/packet/OpenMerchantS2CPacket.h"
#include "network/packet/ExperienceBarUpdateS2CPacket.h"
#include "network/packet/EntityVariantS2CPacket.h"
#include "network/packet/ItemFrameUpdateS2CPacket.h"
#include "network/packet/EntityEmoteS2CPacket.h"
#include "network/packet/StatusEffectsS2CPacket.h"
#include "network/packet/EntityStatusS2CPacket.h"
#include "village/PointOfInterest.h"
#include "network/packet/CraftingCursorS2CPacket.h"
#include "network/packet/ExplosionS2CPacket.h"
#include "network/packet/WorldTimeUpdateS2CPacket.h"
#include "world/ChestLoot.h"
#include "world/StructureEntitySpawns.h"
#include "world/LootTables.h"
#include "world/RecipeManager.h"
#include "world/structure/StructureBootstrap.h"
#include "world/structure/StructureManager.h"
#include "world/gen/BiomeRegistry.h"
#include "world/WorldGenSettings.h"
#include "world/structure/VillageGenerator.h"
#include "server/command/GameRule.h"
#include "block/Blocks.h"
#include "util/Random.h"
#include "util/math/BlockPos.h"
#include "world/WorldSaveHandler.h"
#include "inventory/ItemRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <random>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

using namespace ::network::packet::s2c::play;

namespace server {

bool IntegratedServer::handleAnimalAttack(int entityId) {
    advanceAnimalsToNow();

    // ---- Java PlayerEntity.attack(entity) port ----
    // Player state needed for cooldown progress, crits and knockback.
    double playerX = 0.0;
    double playerY = 0.0;
    double playerZ = 0.0;
    float playerYaw = 0.0f;
    bool onGround = false;
    double fallDist = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerX = playerX_;
        playerY = playerY_;
        playerZ = playerZ_;
        playerYaw = playerYaw_;
        onGround = playerOnGround_;
        fallDist = fallDistance_;
    }
    // Java PlayerEntity.attack -> AbstractDecorationEntity.handleAttack ->
    // ItemFrameEntity.damage: handleAttack consumes the attack before any
    // damage math — a FILLED frame pops its held item and survives; an
    // EMPTY frame breaks and drops the item_frame (method_6936, bl=true).
    // No knockback, crit, weapon wear or damage packet applies.
    {
        entity::ItemFrameEntity* frame = nullptr;
        double frameX = 0.0, frameY = 0.0, frameZ = 0.0;
        int poppedItemId = 0;
        int poppedItemCount = 0;
        bool frameHasItem = false;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            const auto found = animals_.find(entityId);
            if (found != animals_.end() && found->second &&
                !found->second->isDead() &&
                found->second->getDimension() == playerDimension_) {
                if (auto* candidate = dynamic_cast<entity::ItemFrameEntity*>(
                        found->second.get())) {
                    const Math::Box& box = candidate->getBoundingBox();
                    const double nx = std::clamp(playerX, box.x1, box.x2);
                    const double ny = std::clamp(playerY, box.y1, box.y2);
                    const double nz = std::clamp(playerZ, box.z1, box.z2);
                    const double ddx = nx - playerX;
                    const double ddy = ny - playerY;
                    const double ddz = nz - playerZ;
                    if (ddx * ddx + ddy * ddy + ddz * ddz < 36.0) {
                        frame = candidate;
                        frameX = candidate->getX();
                        frameY = candidate->getY();
                        frameZ = candidate->getZ();
                        frameHasItem = frame->hasItem();
                        poppedItemId = frame->getHeldItemId();
                        poppedItemCount = frame->getHeldCount();
                    }
                }
            }
        }
        if (frame) {
            const auto now = std::chrono::steady_clock::now();
            {
                std::lock_guard<std::mutex> lock(playerStateMutex_);
                lastAttackTime_ = now;
                hasAttacked_ = true;
            }
            if (frameHasItem) {
                {
                    std::lock_guard<std::mutex> lock(animalsMutex_);
                    if (const auto it = animals_.find(entityId);
                        it != animals_.end() && it->second.get() == frame)
                        frame->clearHeldItem();
                }
                // Java tracked-data update: ITEM_STACK cleared.
                auto update = std::make_shared<
                    ::network::packet::s2c::play::ItemFrameUpdateS2CPacket>();
                update->entityId = entityId;
                update->itemId = 0;
                update->count = 0;
                update->mapId = -1;
                update->rotation = -1;
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                networkHandler_->sendPacket(update);
                // method_6936(attacker, false): drop the popped stack at
                // the frame (itemDropChance = 1.0).
                dropItemStack(poppedItemId, poppedItemCount,
                              frameX, frameY + 0.5, frameZ);
            } else {
                // Empty frame: Java onBreak drops the item_frame item;
                // damage(1e9) runs the normal death path (despawn sweep).
                {
                    std::lock_guard<std::mutex> lock(animalsMutex_);
                    if (const auto it = animals_.find(entityId);
                        it != animals_.end() && it->second.get() == frame)
                        frame->damage(1.0e9f);
                }
                const auto* frameDef = inventory::ItemRegistry::byIdentifier(
                    "minecraft:item_frame");
                if (frameDef)
                    dropItemStack(frameDef->id, 1,
                                  frameX, frameY + 0.5, frameZ);
            }
            return true;
        }
    }
    const bool sprinting = networkHandler_ && networkHandler_->isSprinting();
    const bool creative = networkHandler_ && networkHandler_->gameModeId() == 1;

    // Held item + Java attribute totals (ATTACK_DAMAGE/ATTACK_SPEED).
    inventory::ItemStack held;
    int heldSlot = -1;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        heldSlot = playerInventory_.getSelectedSlot();
        if (heldSlot >= 0 && heldSlot < inventory::PlayerInventory::HOTBAR_SIZE)
            held = playerInventory_.main[heldSlot];
    }
    auto attrs = inventory::combatAttributesForItem(held.item);
    const int lootingLevel =
        enchantment::effectiveLevel(held, enchantment::LOOTING);
    {
        // Java StatusEffects attribute modifiers: STRENGTH +3 and
        // WEAKNESS -4 per level on ATTACK_DAMAGE (additive); HASTE and
        // MINING_FATIGUE scale ATTACK_SPEED by ±10% per level.
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        const int strAmp =
            effect::amplifier(playerEffects_, effect::Id::STRENGTH);
        const int weakAmp =
            effect::amplifier(playerEffects_, effect::Id::WEAKNESS);
        if (strAmp >= 0) attrs.attackDamage += 3.0f * (strAmp + 1);
        if (weakAmp >= 0) attrs.attackDamage -= 4.0f * (weakAmp + 1);
        attrs.attackDamage = std::max(0.0f, attrs.attackDamage);
        const int hasteAmp =
            effect::amplifier(playerEffects_, effect::Id::HASTE);
        const int fatigueAmp =
            effect::amplifier(playerEffects_, effect::Id::MINING_FATIGUE);
        if (hasteAmp >= 0)
            attrs.attackSpeed *= 1.0f + 0.1f * (hasteAmp + 1);
        if (fatigueAmp >= 0)
            attrs.attackSpeed = std::max(
                0.0f, attrs.attackSpeed *
                          (1.0f - 0.1f * (fatigueAmp + 1)));
    }

    // Java getAttackCooldownProgress(0.5): ticks since last attack over
    // the item's charge time (20 / attackSpeed ticks).
    const auto now = std::chrono::steady_clock::now();
    double elapsedTicks = 1.0e9; // first attack counts as fully charged
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (hasAttacked_)
            elapsedTicks = std::chrono::duration<double>(
                now - lastAttackTime_).count() * 20.0;
    }
    const float chargeTicks = inventory::attackCooldownTicks(attrs);
    const float h = std::clamp(
        static_cast<float>((elapsedTicks + 0.5) / chargeTicks), 0.0f, 1.0f);
    const bool strong = h > 0.9f;
    const bool sprintKb = sprinting && strong;
    const bool crit = strong && fallDist > 0.0 && !onGround && !sprinting;

    ::network::packet::s2c::play::EntityDamageS2CPacket response;
    std::vector<::network::packet::s2c::play::EntityDamageS2CPacket>
        sweepResponses;
    std::vector<std::tuple<std::string, double, double, double, float>>
        sweepDeadLoot;
    std::string deadAnimalLootName;
    std::string attackedMobId;
    float deadMobExperience = 0.0f;
    float totalDamage = 0.0f;
    bool sweepHit = false;
    bool weaponDamaged = false;
    inventory::ItemStack weaponResult;
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        const auto found = animals_.find(entityId);
        if (found == animals_.end() || found->second->isDead()) {
            // ::util::Logger::info("Combat", "handleAnimalAttack: entity " + std::to_string(entityId) +
            //                      (found == animals_.end() ? " not found (" + std::to_string(animals_.size()) + " animals)" : " is dead"));
            return false;
        }
        if (found->second->getDimension() != playerDimension_) return false;
        auto& animal = *found->second;
        const auto* reachType = animal.getType();
        const bool reachIsDragon = reachType &&
            reachType->identifier == "minecraft:ender_dragon";
        // Java reaches the target's bounding box, not its origin —
        // matters for the Ender Dragon whose body extends far past its
        // position (Java hits its part entities instead).
        const Math::Box& targetBox = animal.getBoundingBox();
        const double nx = std::clamp(playerX, targetBox.x1, targetBox.x2);
        const double ny = std::clamp(playerY, targetBox.y1, targetBox.y2);
        const double nz = std::clamp(playerZ, targetBox.z1, targetBox.z2);
        const double ddx = nx - playerX;
        const double ddy = ny - playerY;
        const double ddz = nz - playerZ;
        bool inReach = ddx * ddx + ddy * ddy + ddz * ddz < 36.0;
        if (!inReach && reachIsDragon) {
            // Java hits the dragon's 8 EnderDragonPart hitboxes (head,
            // neck, body, 3 tails, 2 wings). Our single entity stands in
            // for all of them — test the same approximate part anchors
            // the explosion path uses, with Java's part half-extents.
            // Order matches EnderDragonBrain::partAnchors.
            static constexpr float kPartHalf[8][3] = {
                {0.5f, 0.5f, 0.5f},   // head  1x1x1
                {1.5f, 1.5f, 1.5f},   // neck  3x3x3
                {2.5f, 1.5f, 2.5f},   // body  5x3x5
                {1.0f, 1.0f, 1.0f},   // tail1 2x2x2
                {2.0f, 1.0f, 2.0f},   // tail2 4x2x4
                {2.0f, 1.0f, 2.0f},   // tail3 4x2x4
                {2.0f, 1.0f, 2.0f},   // wingR 4x2x4
                {2.0f, 1.0f, 2.0f},   // wingL 4x2x4
            };
            auto& brain = dragonMindFor(entityId, animal);
            const auto parts = brain.partAnchors(animal);
            for (std::size_t p = 0; p < parts.size(); ++p) {
                const double px = std::clamp(
                    playerX, parts[p].pos.x - kPartHalf[p][0],
                    parts[p].pos.x + kPartHalf[p][0]);
                const double py = std::clamp(
                    playerY, parts[p].pos.y - kPartHalf[p][1],
                    parts[p].pos.y + kPartHalf[p][1]);
                const double pz = std::clamp(
                    playerZ, parts[p].pos.z - kPartHalf[p][2],
                    parts[p].pos.z + kPartHalf[p][2]);
                const double pdx = px - playerX;
                const double pdy = py - playerY;
                const double pdz = pz - playerZ;
                if (pdx * pdx + pdy * pdy + pdz * pdz < 36.0) {
                    inReach = true;
                    break;
                }
            }
        }
        if (!inReach) {
            // ::util::Logger::info("Combat", "handleAnimalAttack: entity " + std::to_string(entityId) + " too far");
            return false;
        }
        // Attack accepted — restart the cooldown meter (Java
        // resetLastAttackedTicks).
        {
            std::lock_guard<std::mutex> plock(playerStateMutex_);
            lastAttackTime_ = now;
            hasAttacked_ = true;
        }

        const auto* type = animal.getType();
        const std::string mobId = type ? type->identifier : "";
        attackedMobId = mobId;
        const auto group = enchantment::mobGroupForId(mobId);
        // Java: f = ATTACK_DAMAGE * (0.2 + h*h*0.8); g = enchantDamage * h;
        // crit multiplies f by 1.5; total = f + g.
        float f = attrs.attackDamage * (0.2f + h * h * 0.8f);
        const float g = enchantment::attackDamageBonus(held, group) * h;
        if (crit) f *= 1.5f;
        totalDamage = f + g;
        const int kbLevels =
            enchantment::combatEnchantLevel(held, enchantment::KNOCKBACK) +
            (sprintKb ? 1 : 0);
        const int fireAspect =
            enchantment::combatEnchantLevel(held, enchantment::FIRE_ASPECT);
        const int sweepLevel =
            enchantment::combatEnchantLevel(held, enchantment::SWEEPING_EDGE);
        // Java sweep: strong, grounded, non-crit, non-sprint-knockback hit
        // with a sword.
        sweepHit = strong && !crit && !sprintKb && onGround &&
                   inventory::isSwordItem(held.item);
        const float yawRad = playerYaw * (3.14159265358979323846f / 180.0f);

        // Java EnderDragonEntity.damagePart: the dragon routes damage
        // through its phase brain (part approximation, sitting negation,
        // killing blows divert to DYING at 1 HP).
        const bool isDragonTarget = mobId == "minecraft:ender_dragon";
        const bool hitLanded = isDragonTarget
            ? damageDragonEntity(entityId, animal, totalDamage,
                                 server::EnderDragonBrain::DamageKind::kMelee,
                                 playerX, playerY + 1.2, playerZ)
            : animal.damage(totalDamage);
        if (hitLanded) {
            // Java PlayerEntity.attack: a landed hit adds 0.1 exhaustion
            // (addExhaustion no-ops for invulnerable/creative players).
            addPlayerExhaustion(0.1f);
            // Java LivingEntity.damage: every damaging hit applies 0.4
            // knockback radially away from the attacker; PlayerEntity.
            // attack adds i*0.5 behind the player's facing on top when the
            // knockback level (enchant + sprint) is > 0.
            const double bdx = animal.getX() - playerX;
            const double bdz = animal.getZ() - playerZ;
            const double bl = std::hypot(bdx, bdz);
            const double nx = bl > 1e-4 ? bdx / bl : -std::sin(yawRad);
            const double nz = bl > 1e-4 ? bdz / bl :  std::cos(yawRad);
            const float kbBonus = kbLevels * 0.5f;
            animal.applyKnockback(
                nx * 0.4f - std::sin(yawRad) * kbBonus,
                std::max(0.4f, kbBonus),
                nz * 0.4f + std::cos(yawRad) * kbBonus);
            // Java fire aspect: setOnFireFor(max(1, level*4)) seconds.
            if (fireAspect > 0)
                animal.setBurnTicks(std::max(20, fireAspect * 4 * 20));
            // Java DamageEnchantment.onTargetDamaged: bane of arthropods
            // inflicts Slowness IV for 20+rand(10*level) ticks.
            if (group == enchantment::MobGroup::kArthropod) {
                const int bane = enchantment::combatEnchantLevel(
                    held, enchantment::BANE_OF_ARTHROPODS);
                if (bane > 0) {
                    std::mt19937 baneRng(std::random_device{}());
                    animal.applyMobEffect(
                        effect::Id::SLOWNESS, 3,
                        20 + static_cast<int>(baneRng() %
                                              static_cast<unsigned>(10 * bane)));
                }
            }
            // Java itemStack.postHit: weapons lose durability; unbreaking
            // gives a 1/(level+1) chance to skip the loss.
            if (!creative && heldSlot >= 0 &&
                inventory::itemMaxDamage(held.item) > 0) {
                const int unb = enchantment::combatEnchantLevel(
                    held, enchantment::UNBREAKING);
                bool applyWear = true;
                if (unb > 0) {
                    std::mt19937 wearRng(std::random_device{}());
                    std::uniform_int_distribution<int> wear(0, unb);
                    applyWear = wear(wearRng) == 0;
                }
                if (applyWear) {
                    weaponResult = held;
                    ++weaponResult.damage;
                    const int maxDmg = inventory::itemMaxDamage(held.item);
                    if (weaponResult.damage >= maxDmg)
                        weaponResult = inventory::ItemStack{};
                    weaponDamaged = true;
                }
            }
            // Java sweep attack: every other LivingEntity within 3
            // blocks of the player takes 1 + sweeping*f damage.
            if (sweepHit) {
                const float sweepMult = sweepLevel > 0
                    ? 1.0f - 1.0f / static_cast<float>(sweepLevel + 1)
                    : 0.0f;
                const float sweepDamage = 1.0f + sweepMult * f;
                for (auto& [otherId, other] : animals_) {
                    if (otherId == entityId || !other || other->isDead())
                        continue;
                    if (other->getDimension() != playerDimension_)
                        continue;
                    const double ox = other->getX() - playerX;
                    const double oy = other->getY() - playerY;
                    const double oz = other->getZ() - playerZ;
                    if (ox * ox + oy * oy + oz * oz >= 9.0) continue;
                    const bool otherIsDragon =
                        other->getType() &&
                        other->getType()->identifier == "minecraft:ender_dragon";
                    if (otherIsDragon
                            ? !damageDragonEntity(otherId, *other, sweepDamage,
                                                  server::EnderDragonBrain::
                                                      DamageKind::kMelee,
                                                  playerX, playerY + 1.2,
                                                  playerZ)
                            : !other->damage(sweepDamage)) continue;
                    other->applyKnockback(
                        -std::sin(yawRad) * 0.4, 0.4,
                        std::cos(yawRad) * 0.4);
                    ::network::packet::s2c::play::EntityDamageS2CPacket sp;
                    sp.entityId = otherId;
                    sp.health = other->getHealth();
                    sp.dead = other->isDead();
                    sp.x = other->getX(); sp.y = other->getY(); sp.z = other->getZ();
                    sp.velocityX = other->getVelocityX();
                    sp.velocityY = other->getVelocityY();
                    sp.velocityZ = other->getVelocityZ();
                    sp.sweep = true;
                    sp.damage = sweepDamage;
                    sp.fireTicks = other->getBurnTicks();
                    sweepResponses.push_back(sp);
                    if (other->isDead()) {
                        if (const auto* ot = other->getType())
                            sweepDeadLoot.emplace_back(
                                ot->identifier, other->getX(),
                                other->getY() + 0.5, other->getZ(),
                                mobExperiencePoints(*ot));
                    }
                }
            }
        }
        response.entityId = entityId;
        response.health = animal.getHealth();
        response.dead = animal.isDead();
        response.x = animal.getX();
        response.y = animal.getY();
        response.z = animal.getZ();
        response.velocityX = animal.getVelocityX();
        response.velocityY = animal.getVelocityY();
        response.velocityZ = animal.getVelocityZ();
        response.critical = crit;
        response.strong = strong;
        response.sprintKnockback = sprintKb;
        response.damage = totalDamage;
        response.fireTicks = animal.getBurnTicks();
        if (animal.isDead()) {
            if (const auto* type = animal.getType()) {
                deadAnimalLootName = type->identifier;
                deadMobExperience = mobExperiencePoints(*type);
            }
            // Java EnderDragonFight.crystalDestroyed is handled in the
            // dead-entity sweep (covers every damage source).
        } else {
            // Java EndermanEntity: blinks to a nearby safe spot when hurt.
            const auto* hurtType = animal.getType();
            if (hurtType && hurtType->identifier == "minecraft:enderman" &&
                serverWorld_) {
                std::mt19937 blinkRng(std::random_device{}());
                std::uniform_real_distribution<double> offset(-8.0, 8.0);
                std::uniform_real_distribution<double> lift(-2.0, 4.0);
                const Math::Box bounds = animal.getBoundingBox();
                const double halfWidth = (bounds.x2 - bounds.x1) * 0.5;
                const double height = bounds.y2 - bounds.y1;
                for (int attempt = 0; attempt < 8; ++attempt) {
                    const double nx = animal.getX() + offset(blinkRng);
                    const double ny = animal.getY() + lift(blinkRng);
                    const double nz = animal.getZ() + offset(blinkRng);
                    const Math::Box box(nx - halfWidth, ny, nz - halfWidth,
                                        nx + halfWidth, ny + height, nz + halfWidth);
                    if (serverWorld_->collides(box)) continue;
                    if (serverWorld_->getBlock(static_cast<int>(std::floor(nx)),
                                               static_cast<int>(std::floor(ny)) - 1,
                                               static_cast<int>(std::floor(nz))) == 0)
                        continue;
                    animal.setPosition(nx, ny, nz, animal.getYaw(), animal.getPitch());
                    animal.resetMotion();
                    break;
                }
            }
        }
    }
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(std::make_shared<::network::packet::s2c::play::EntityDamageS2CPacket>(response));
        for (const auto& sp : sweepResponses)
            networkHandler_->sendPacket(
                std::make_shared<::network::packet::s2c::play::EntityDamageS2CPacket>(sp));
    }
    for (const auto& [name, x, y, z, xp] : sweepDeadLoot) {
        dropEntityLoot(name, x, y, z, lootingLevel);
        // Java: sweep kills drop physical XP orbs, not instant XP.
        if (xp > 0.0f)
            spawnExperienceOrbs(x, y, z, static_cast<int>(xp), playerDimension_);
    }
    if (weaponDamaged && heldSlot >= 0) {
        {
            std::lock_guard<std::mutex> lock(inventoryMutex_);
            playerInventory_.setSlotByIndex(heldSlot, weaponResult);
        }
        // sendInventorySync locks inventoryMutex_ itself — call unlocked.
        sendInventorySync();
    }
    if (response.dead && !deadAnimalLootName.empty()) {
        // Java: LivingEntity.dropLoot -> entity loot table.
        dropEntityLoot(deadAnimalLootName, response.x, response.y + 0.5, response.z,
                       lootingLevel);
        // Java: killing a mob drops XP orbs worth experiencePoints.
        if (deadMobExperience > 0.0f)
            spawnExperienceOrbs(response.x, response.y, response.z,
                                static_cast<int>(deadMobExperience),
                                playerDimension_);
    }
    // Java LivingEntity.damage -> PLAYER_HURT_ENTITY (every damaging hit)
    // and PLAYER_KILLED_ENTITY per kill (primary target + sweep victims).
    {
        server::advancement::TriggerContext ctx = advancementContext();
        ctx.entityType = attackedMobId;
        ctx.entityDx = response.x - ctx.x;
        ctx.entityDy = response.y - ctx.y;
        ctx.entityDz = response.z - ctx.z;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            if (const auto it = animals_.find(entityId); it != animals_.end())
                ctx.entityDimension = ::world::dimensionName(
                    it->second->getDimension());
        }
        fireAdvancements("player_hurt_entity", ctx);
        if (response.dead && !attackedMobId.empty()) {
            fireAdvancements("player_killed_entity", ctx);
        }
        for (const auto& [name, x, y, z, xp] : sweepDeadLoot) {
            server::advancement::TriggerContext sctx = ctx;
            sctx.entityType = name;
            sctx.entityDx = x - ctx.x;
            sctx.entityDy = y - ctx.y;
            sctx.entityDz = z - ctx.z;
            fireAdvancements("player_killed_entity", sctx);
        }
    }
    return true;
}



void IntegratedServer::advanceAnimalsToNow() {
    // Entities in non-player dimensions are skipped per-entity below;
    // the End dragon must keep ticking while the player is in the End.
    std::lock_guard<std::mutex> tickLock(animalTickMutex_);
    const auto now = std::chrono::steady_clock::now();
    if (lastAnimalTickTime_ == std::chrono::steady_clock::time_point{}) {
        lastAnimalTickTime_ = now;
        return;
    }

    constexpr auto tickPeriod = std::chrono::milliseconds(50);
    auto elapsed = now - lastAnimalTickTime_;
    lastAnimalTickTime_ = now;
    elapsed = std::min(elapsed, std::chrono::steady_clock::duration(std::chrono::seconds(1)));
    animalTickRemainder_ += elapsed;
    int ticks = 0;
    while (animalTickRemainder_ >= tickPeriod && ticks < 20) {
        animalTickRemainder_ -= tickPeriod;
        ++ticks;
    }
    if (ticks == 0) return;

    std::lock_guard<std::mutex> animalsLock(animalsMutex_);
    double playerX = 0.0;
    double playerZ = 0.0;
    int playerChunkX = 0;
    int playerChunkZ = 0;
    {
        std::lock_guard<std::mutex> playerLock(playerStateMutex_);
        playerX = playerX_;
        playerZ = playerZ_;
        playerChunkX = static_cast<int>(std::floor(playerX / 16.0));
        playerChunkZ = static_cast<int>(std::floor(playerZ / 16.0));
    }
    // Entities only simulate within a 2-chunk radius of the player, matching
    // Minecraft's ticking-distance behavior and keeping idle entities cheap.
    constexpr int tickChunkRadius = 2;
    for (auto animal = animals_.begin(); animal != animals_.end();) {
        // Only dead entities are removed here. Live entities are never
        // culled by distance — Java saves every entity with its chunk
        // and despawns mobs only while their chunk is entity-ticking
        // (the checkDespawn rules in the tick loop below).
        if (animal->second->isDead()) {
            // Java EnderDragonFight.crystalDestroyed: notify the dragon
            // brain for ANY crystal death (melee, explosion, fire, ...).
            {
                const auto* deadType = animal->second->getType();
                if (deadType &&
                    deadType->identifier == "minecraft:ender_crystal") {
                    notifyCrystalDestroyed(animal->first,
                                           animal->second->getX(),
                                           animal->second->getY(),
                                           animal->second->getZ());
                }
            }
            if (animal->second->getDimension() == ::world::Dimension::End) {
                const auto* type = animal->second->getType();
                if (type && type->identifier == "minecraft:ender_dragon") {
                    // Java EnderDragonEntity.updatePostDeath: the corpse
                    // keeps ticking for 200 ticks — rises 0.1/tick, spins
                    // 20°/tick, emits explosion particles (180-200) and
                    // drips XP orbs (>150, 8% every 5th tick + 20% at 200)
                    // — before dragonKilled() cleanup and removal.
                    // tickDragonDeathAnims drives it; status 201 starts
                    // the client's death-beam renderer. The corpse stays
                    // in animals_ for the whole 200-tick sequence, so
                    // only arm the animation once — re-initializing here
                    // every sweep would pin ticks at 0 and the corpse
                    // would rise/spin forever.
                    if (dragonDeathAnims_.find(animal->first) ==
                        dragonDeathAnims_.end()) {
                        const bool firstKill = !dragonKilledBefore_;
                        dragonKilledBefore_ = true;
                        dragonDeathAnims_[animal->first] =
                            DragonDeathAnim{0, firstKill ? 12000 : 500,
                                            firstKill};
                        sendEntityStatus(animal->first, 201);
                    }
                    ++animal;
                    continue;
                }
            }
            // Java SlimeEntity.remove: a slime/magma_cube larger than
            // size 1 splits into two children one size smaller.
            {
                const auto* splitType = animal->second->getType();
                const int parentSize = animal->second->getMobSize();
                if (splitType && parentSize > 1 &&
                    (splitType->identifier == "minecraft:slime" ||
                     splitType->identifier == "minecraft:magma_cube")) {
                    const int childSize = parentSize - 1;
                    const int childTypeId = animal->second->getTypeId();
                    const auto childDim = animal->second->getDimension();
                    const double sx = animal->second->getX();
                    const double sy = animal->second->getY();
                    const double sz = animal->second->getZ();
                    std::mt19937 splitRng(
                        static_cast<std::uint32_t>(animal->first) * 747796405u +
                        static_cast<std::uint32_t>(parentSize));
                    std::uniform_real_distribution<double> offset(-0.5, 0.5);
                    for (int i = 0; i < 2; ++i) {
                        int childId = 2000000000;
                        while (animals_.find(childId) != animals_.end())
                            ++childId;
                        const double cx = sx + offset(splitRng);
                        const double cz = sz + offset(splitRng);
                        auto child = std::make_shared<
                            entity::PassiveAnimalEntity>(
                                childTypeId, childId, cx, sy, cz);
                        child->setDimension(childDim);
                        child->setMobSize(childSize);
                        child->setVelocity(offset(splitRng) * 0.2, 0.2,
                                           offset(splitRng) * 0.2);
                        animals_.emplace(childId, std::move(child));
                        auto spawnPacket = std::make_shared<
                            ::network::packet::s2c::play::EntitySpawnS2CPacket>();
                        spawnPacket->id = childId;
                        spawnPacket->entityData = childTypeId;
                        spawnPacket->x = cx; spawnPacket->y = sy;
                        spawnPacket->z = cz;
                        spawnPacket->dimension = static_cast<int>(childDim);
                        pendingEntitySpawnPackets_.push_back(
                            std::move(spawnPacket));
                        auto variantPacket = std::make_shared<
                            ::network::packet::s2c::play::EntityVariantS2CPacket>();
                        variantPacket->entityId = childId;
                        variantPacket->variant = std::to_string(childSize);
                        pendingEntitySpawnPackets_.push_back(
                            std::move(variantPacket));
                    }
                }
            }
            // Java remove(): the corpse vanishes the moment it dies.
            // Do not also enqueue this ID; the despawn packet below is
            // already sent immediately, preventing duplicate despawn glitches.
            if (networkHandler_) {
                auto despawn = std::make_shared<
                    ::network::packet::s2c::play::EntityDespawnS2CPacket>();
                despawn->entityId = animal->first;
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                networkHandler_->sendPacket(despawn);
            }
            villagerTrades_.erase(animal->first);
            villagerInteractCooldown_.erase(animal->first);
            boatInteractCooldown_.erase(animal->first);
            // A destroyed vehicle ejects its rider (Java Entity.remove ->
            // stopRiding for every passenger).
            bool ejectedRider = false;
            {
                std::lock_guard<std::mutex> plock(playerStateMutex_);
                if (playerVehicleId_ == animal->first) {
                    playerVehicleId_ = -1;
                    playerX_ += 1.0;
                    ejectedRider = true;
                }
            }
            if (ejectedRider) sendPassengersUpdate(-1, {});
            // Java BoatEntity: breaking — fall damage or attacks — drops
            // the corresponding <wood>_boat item. dropLoot() is a stub
            // for every entity, so handle the boat case here like the
            // item-frame pops above.
            {
                const auto* deadType = animal->second->getType();
                if (deadType && deadType->identifier == "minecraft:boat") {
                    const std::string& wood = animal->second->getVariant();
                    if (const auto* boatDef =
                            inventory::ItemRegistry::byIdentifier(
                                "minecraft:" + wood + "_boat")) {
                        dropItemStack(boatDef->id, 1,
                                      animal->second->getX(),
                                      animal->second->getY() + 0.5,
                                      animal->second->getZ());
                    }
                }
            }
            // Java PoiManager: a dead villager releases its job site so
            // another villager can claim it.
            for (auto site = claimedJobSites_.begin();
                 site != claimedJobSites_.end();) {
                if (site->second == animal->first) site = claimedJobSites_.erase(site);
                else ++site;
            }
            animal = animals_.erase(animal);
        } else {
            ++animal;
        }
    }
    entity::ai::AiContext animalContext;
    // Simulation reads must never trigger worldgen: this sweep runs with
    // animalsMutex_ held, and a synchronous chunk generation here stalls
    // every packet handler (VehicleMove/PlayerInput included) — the
    // "server freeze" seen when riding into the generation frontier.
    // Java loads chunks for entity collision, but its loader is
    // ticket-prioritized; our equivalent rule (already used by the
    // fluid ticks) is unloaded == air/passable for simulation queries.
    animalContext.collides = [this](const Math::Box& box) {
        return serverWorld_ && serverWorld_->collidesIfLoaded(box);
    };
    animalContext.getBlockId = [this](int x, int y, int z) -> std::uint16_t {
        std::uint16_t id = 0;
        if (serverWorld_ && serverWorld_->getBlockIfLoaded(x, y, z, id))
            return id;
        return static_cast<std::uint16_t>(block::BlockId::AIR);
    };
    animalContext.setBlockId = [this](int x, int y, int z, std::uint16_t blockId) -> bool {
        if (!serverWorld_ ||
            !serverWorld_->setBlockIfLoaded(x, y, z, blockId)) return false;
        sendBlockUpdate(x, y, z, blockId, playerDimension_);
        return true;
    };
    // Java player targeting: spectators are invisible to mob AI; creative
    // players provoke but aren't attack targets (playerAttackable).
    const auto playerGameModeId = [this]() -> int {
        return networkHandler_ ? networkHandler_->gameModeId() : -1;
    };
    animalContext.nearestPlayer = [this, playerX, playerZ, playerGameModeId]() -> std::optional<Math::Vec3d> {
        // Java: spectator players can't be targeted or seen by mobs.
        if (playerGameModeId() == 3) return std::nullopt;
        double y = 0.0;
        {
            std::lock_guard<std::mutex> playerLock(playerStateMutex_);
            y = playerY_;
        }
        return Math::Vec3d(playerX, y, playerZ);
    };
    animalContext.mobGriefing = ::server::command::GameRule::getBool("mobGriefing", true);
    // Hostile-mob hooks: enderman stare aggro reads the player's look
    // angles; melee/fireball damage goes through hurtPlayer.
    animalContext.playerLookAngles = [this, playerGameModeId]() -> std::optional<std::array<float, 2>> {
        if (playerGameModeId() == 3) return std::nullopt;
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        return std::array<float, 2>{playerYaw_, playerPitch_};
    };
    animalContext.playerAttackable = [playerGameModeId]() -> bool {
        const int mode = playerGameModeId();
        return mode != 1 && mode != 3;   // creative / spectator
    };
    // Java EndermanEntity.isPlayerStaring: a carved pumpkin worn as a
    // helmet prevents the stare from registering.
    animalContext.playerWearingPumpkin = [this]() -> bool {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        const auto& helmet = playerInventory_.armor[0]; // head slot
        if (helmet.isEmpty()) return false;
        const auto* def = inventory::ItemRegistry::byId(helmet.item);
        return def && def->identifier.find("carved_pumpkin") != std::string::npos;
    };
    animalContext.playerWearingGoldArmor = [this]() -> bool {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        for (const auto& stack : playerInventory_.armor) {
            if (stack.isEmpty()) continue;
            const auto* def = inventory::ItemRegistry::byId(stack.item);
            if (def && def->identifier.rfind("minecraft:golden_", 0) == 0)
                return true;
        }
        return false;
    };
    // Java TemptGoal food check: the nearest player's main/off-hand item
    // identifiers. Empty strings = empty hands.
    animalContext.playerHeldItems =
        [this, playerGameModeId]() -> std::optional<std::array<std::string, 2>> {
        if (playerGameModeId() == 3) return std::nullopt;
        const auto identOf = [](const inventory::ItemStack& stack) {
            if (stack.isEmpty()) return std::string();
            const auto* def = inventory::ItemRegistry::byId(stack.item);
            return def ? std::string(def->identifier) : std::string();
        };
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        return std::array<std::string, 2>{
            identOf(playerInventory_.getMainHandStack()),
            identOf(playerInventory_.offHand[0])};
    };
    animalContext.nearestPiglinGold = [this](::world::Dimension dimension,
                                              double x, double y, double z,
                                              double range)
        -> std::optional<entity::ai::AiContext::PiglinItemTarget> {
        const auto* gold =
            inventory::ItemRegistry::byIdentifier("minecraft:gold_ingot");
        if (!gold) return std::nullopt;
        const double rangeSq = range * range;
        double nearestSq = rangeSq;
        std::optional<entity::ai::AiContext::PiglinItemTarget> target;
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        for (const auto& entry : droppedItems_) {
            if (!entry.item || entry.dimension != dimension ||
                entry.item->getItemId() != gold->id ||
                entry.item->getCount() <= 0 ||
                entry.item->getPickupDelay() > 0 ||
                entry.item->isThrownProjectile()) continue;
            const double dx = entry.item->getX() - x;
            const double dy = entry.item->getY() - y;
            const double dz = entry.item->getZ() - z;
            const double distanceSq = dx * dx + dy * dy + dz * dz;
            if (distanceSq >= nearestSq) continue;
            nearestSq = distanceSq;
            target = entity::ai::AiContext::PiglinItemTarget{
                entry.item->getId(), entry.item->getX(), entry.item->getY(),
                entry.item->getZ()};
        }
        return target;
    };
    animalContext.pickupPiglinGold = [this](::world::Dimension dimension,
                                             int itemEntityId) {
        const auto* gold =
            inventory::ItemRegistry::byIdentifier("minecraft:gold_ingot");
        if (!gold) return false;
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        for (auto& entry : droppedItems_) {
            if (!entry.item || entry.dimension != dimension ||
                entry.item->getId() != itemEntityId ||
                entry.item->getItemId() != gold->id ||
                entry.item->getCount() <= 0 ||
                entry.item->getPickupDelay() > 0) continue;
            entry.item->setCount(entry.item->getCount() - 1);
            return true;
        }
        return false;
    };
    const auto nearestPiglinMob = [this](
            ::world::Dimension dimension, double x, double y, double z,
            double range, const std::string& identifier)
        -> std::optional<entity::ai::AiContext::PiglinMobTarget> {
        const double rangeSq = range * range;
        double nearestSq = rangeSq;
        std::optional<entity::ai::AiContext::PiglinMobTarget> target;
        for (const auto& [id, animal] : animals_) {
            if (!animal || animal->isDead() ||
                animal->getDimension() != dimension) continue;
            const auto* type = animal->getType();
            if (!type || type->identifier != identifier) continue;
            const double dx = animal->getX() - x;
            const double dy = animal->getY() - y;
            const double dz = animal->getZ() - z;
            const double distanceSq = dx * dx + dy * dy + dz * dz;
            if (distanceSq >= nearestSq) continue;
            nearestSq = distanceSq;
            target = entity::ai::AiContext::PiglinMobTarget{
                id, Math::Vec3d(animal->getX(), animal->getY(),
                                animal->getZ()), animal->getHealth()};
        }
        return target;
    };
    animalContext.nearestZombifiedPiglin =
        [nearestPiglinMob](::world::Dimension dimension, double x,
                           double y, double z, double range) {
            auto target = nearestPiglinMob(dimension, x, y, z, range,
                                            "minecraft:zombie_pigman");
            if (!target)
                target = nearestPiglinMob(dimension, x, y, z, range,
                                           "minecraft:zombified_piglin");
            return target;
        };
    animalContext.nearestPiglinHoglin =
        [nearestPiglinMob](::world::Dimension dimension, double x,
                           double y, double z, double range) {
            return nearestPiglinMob(dimension, x, y, z, range,
                                    "minecraft:hoglin");
        };
    animalContext.nearestPiglinRepellent = [this](
            double x, double y, double z, double range)
        -> std::optional<Math::Vec3d> {
        if (!serverWorld_) return std::nullopt;
        const int centerX = static_cast<int>(std::floor(x));
        const int centerY = static_cast<int>(std::floor(y));
        const int centerZ = static_cast<int>(std::floor(z));
        const int horizontalRange = static_cast<int>(std::ceil(range));
        const double rangeSq = range * range;
        double nearestSq = rangeSq;
        std::optional<Math::Vec3d> target;
        for (int by = centerY - 1; by <= centerY + 2; ++by) {
            for (int bz = centerZ - horizontalRange;
                 bz <= centerZ + horizontalRange; ++bz) {
                for (int bx = centerX - horizontalRange;
                     bx <= centerX + horizontalRange; ++bx) {
                    const double dx = bx + 0.5 - x;
                    const double dz = bz + 0.5 - z;
                    if (dx * dx + dz * dz > rangeSq) continue;
                    std::uint16_t blockId = 0;
                    if (!serverWorld_->getBlockIfLoaded(bx, by, bz, blockId))
                        continue;
                    const std::string& name =
                        block::Blocks::fromRawId(blockId).name;
                    if (name != "minecraft:soul_fire" &&
                        name != "minecraft:soul_torch" &&
                        name != "minecraft:soul_wall_torch" &&
                        name != "minecraft:soul_lantern" &&
                        name != "minecraft:soul_campfire") continue;
                    const double dy = by + 0.5 - y;
                    const double distanceSq = dx * dx + dy * dy + dz * dz;
                    if (distanceSq >= nearestSq) continue;
                    nearestSq = distanceSq;
                    target = Math::Vec3d(bx + 0.5, by + 0.5, bz + 0.5);
                }
            }
        }
        return target;
    };
    animalContext.completePiglinBarter = [this](
            int entityId, ::world::Dimension, double x, double y, double z) {
        piglinInteractCooldown_.erase(entityId);
        for (const auto& drop :
             ::world::LootTables::roll("gameplay/piglin_bartering")) {
            dropItemStack(drop.itemId, drop.count, x, y + 0.5, z);
        }
    };
    animalContext.syncEntityVariant = [this](
            int entityId, const std::string& variant) {
        if (!networkHandler_) return;
        auto packet = std::make_shared<
            ::network::packet::s2c::play::EntityVariantS2CPacket>();
        packet->entityId = entityId;
        packet->variant = variant;
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(packet);
    };
    // Java ProjectileEntity.onEntityHit -> damageEntity: arrows and
    // fireballs strike animals (and the dragon, via its phase brain).
    // Runs inside the animal sweep with animalsMutex_ held.
    animalContext.animalInBox =
        [this](const Math::Box& box,
               std::int32_t excludeId) -> std::int32_t {
        for (const auto& [id, a] : animals_) {
            if (id == excludeId || !a || a->isDead()) continue;
            if (a->getDimension() != playerDimension_) continue;
            if (a->getBoundingBox().intersects(box)) return id;
        }
        return -1;
    };
    animalContext.damageAnimal =
        [this](std::int32_t id, float amount, double hx, double hy,
               double hz) -> bool {
        const auto it = animals_.find(id);
        if (it == animals_.end() || !it->second || it->second->isDead())
            return false;
        auto& a = *it->second;
        const auto* t = a.getType();
        if (t && t->identifier == "minecraft:ender_dragon")
            return damageDragonEntity(id, a, amount,
                server::EnderDragonBrain::DamageKind::kProjectile,
                hx, hy, hz);
        return a.damage(amount);
    };
    // Projectile enchant hooks (Java EnchantmentHelper group checks and
    // LivingEntity.addVelocity / setOnFireFor on the victim).
    animalContext.animalGroup =
        [this](std::int32_t id) -> int {
        const auto it = animals_.find(id);
        if (it == animals_.end() || !it->second) return 0;
        const auto* t = it->second->getType();
        const std::string mobId = t ? t->identifier : "";
        return static_cast<int>(enchantment::mobGroupForId(mobId));
    };
    animalContext.impulseAnimal =
        [this](std::int32_t id, double vx, double vy, double vz) {
        const auto it = animals_.find(id);
        if (it == animals_.end() || !it->second || it->second->isDead())
            return;
        it->second->applyKnockback(vx, vy, vz);
    };
    animalContext.impulsePlayer =
        [this](double vx, double vy, double vz) {
        // Java LivingEntity.addVelocity: additive velocity packet, same
        // channel the riptide dash uses.
        if (!networkHandler_) return;
        auto packet = std::make_shared<
            ::network::packet::s2c::play::EntityVelocityS2CPacket>();
        packet->entityId = 1; // Java player entity id
        packet->velocityX = vx;
        packet->velocityY = vy;
        packet->velocityZ = vz;
        packet->additive = true;
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(packet);
    };
    animalContext.ignitePlayer =
        [this](int ticks) {
        // Java Entity.setOnFireFor(ticks): refresh the burn timer like
        // the lava/fire-block ignition path does. PlayerEntity.
        // setFireTicks clamps invulnerable (creative/spectator) players
        // to <=1 — the overlay only shows while a source is present.
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            playerFireTicks_ = std::max(playerFireTicks_, ticks);
            if (playerAbilities_.invulnerable)
                playerFireTicks_ = std::min(playerFireTicks_, 1);
        }
        sendVitalsUpdate();
    };
    animalContext.igniteAnimal =
        [this](std::int32_t id, int ticks) {
        const auto it = animals_.find(id);
        if (it == animals_.end() || !it->second || it->second->isDead())
            return;
        it->second->setBurnTicks(ticks);
    };
    animalContext.returnProjectileItem =
        [this](std::int32_t ownerId, const inventory::ItemStack& stack,
               int loyalty, double x, double y, double z) {
        // Java TridentEntity/ThrownItemEntity: the carried stack drops
        // as an item entity where the projectile ends; a loyalty level
        // flies it straight back into the owner's inventory instead.
        if (stack.isEmpty()) return;
        if (ownerId == 1 && loyalty > 0) {
            std::vector<std::pair<int, inventory::ItemStack>> changed;
            inventory::ItemStack remaining = stack;
            bool placed = false;
            {
                std::lock_guard<std::mutex> lock(inventoryMutex_);
                const int maxStack =
                    inventory::itemMaxStackCount(remaining.item);
                // Merge into identical stacks first (Java
                // PlayerInventory.insertStack), then empty slots.
                for (int pass = 0; pass < 2 && !placed; ++pass) {
                    for (int slot = 0;
                         slot < inventory::PlayerInventory::MAIN_SIZE &&
                         !remaining.isEmpty(); ++slot) {
                        inventory::ItemStack cur =
                            playerInventory_.getSlotByIndex(slot);
                        if (pass == 0) {
                            if (cur.item != remaining.item ||
                                cur.count >= maxStack ||
                                !itemStackDataEqual(cur, remaining))
                                continue;
                        } else if (!cur.isEmpty()) {
                            continue;
                        }
                        inventory::ItemStack add = remaining;
                        add.count = std::min(remaining.count,
                                             maxStack - cur.count);
                        cur.count += add.count;
                        remaining.count -= add.count;
                        playerInventory_.setSlotByIndex(slot, cur);
                        changed.emplace_back(slot, cur);
                        placed = true;
                        break;
                    }
                }
            }
            if (placed) {
                sendInventorySync();
                return;
            }
        }
        // Loyalty 0 (or a full inventory): the stack drops at the
        // projectile's end position like Java's item entity.
        dropItemStack(stack.item, stack.count, x, y, z);
    };
    // Java Entity.canSee: sample the segment between the eyes for opaque
    // blocks. Runs on the animal thread — serverWorld_ reads only.
    animalContext.hasLineOfSight = [this](const Math::Vec3d& from,
                                          const Math::Vec3d& to) -> bool {
        if (!serverWorld_) return true;
        const double dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
        const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        const int steps = std::max(1, static_cast<int>(dist / 0.25));
        for (int i = 1; i < steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            const int bx = static_cast<int>(std::floor(from.x + dx * t));
            const int by = static_cast<int>(std::floor(from.y + dy * t));
            const int bz = static_cast<int>(std::floor(from.z + dz * t));
            std::uint16_t blockId = 0;
            if (!serverWorld_->getBlockIfLoaded(bx, by, bz, blockId))
                continue;  // unloaded frontier: not a sight blocker
            const auto& def = block::Blocks::fromRawId(blockId);
            if (def.solid && !def.fluid) {
                const std::string& n = def.name;
                if (n.find("glass") == std::string::npos &&
                    n.find("leaves") == std::string::npos &&
                    n.find("bars") == std::string::npos)
                    return false;
            }
        }
        return true;
    };
    animalContext.hurtPlayer = [this](float amount, int attackerId,
                                       double attackerX, double attackerZ) {
        float healthDamage = 0.0f;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            // Java kill credit: remember the attacker so a killing blow
            // can fire entity_killed_player with the killer's type.
            pendingAttackerId_ = attackerId;
            if (const auto it = animals_.find(attackerId);
                it != animals_.end() && it->second) {
                pendingAttackerX_ = it->second->getX();
                pendingAttackerY_ = it->second->getY();
                pendingAttackerZ_ = it->second->getZ();
            }
            // Java LivingEntity.method_6061: a shield raised >= 5 ticks
            // blocks frontal hits — no damage, no knockback, shield wears.
            if (isBlockingPlayerHitLocked(attackerX, attackerZ)) {
                damageBlockingShieldLocked(amount);
                healthDamage = 0.0f;
            } else {
                healthDamage = damagePlayerLocked(amount, true, true,
                                                  PlayerDamageKind::kGeneric,
                                                  false, 0.1f);
            }
        }
        syncVitalsIfChanged();
        // Java LivingEntity.damage: a landed hit applies 0.4 takeKnockback
        // away from the attacker (attacker-minus-victim direction).
        if (healthDamage > 0.0f)
            sendPlayerKnockback(attackerX, attackerZ);
        // Java EnchantmentHelper.onUserDamaged -> ThornsEnchantment: any
        // damage dealt wears thorns armor (3 on a reflect proc, else 1);
        // the attacker takes 1-4 thorns damage with p = 0.15*level.
        if (healthDamage > 0.0f) triggerThorns(attackerId);
    };
    // Iron-golem hooks (Java IronGolemEntity.attackMob): nearestHostile
    // scans animals_ for the closest Category::Monster; damageEntity
    // applies melee damage through the normal damage() path. Both run on
    // the animal thread while animalsMutex_ is already held.
    animalContext.nearestHostile = [this](double maxDist, double x, double y,
                                          double z)
        -> std::optional<std::pair<int, Math::Vec3d>> {
        double bestSq = maxDist * maxDist;
        std::optional<std::pair<int, Math::Vec3d>> best;
        for (const auto& [id, other] : animals_) {
            if (!other || other->isDead()) continue;
            const auto* type = other->getType();
            if (!type || type->category != entity::EntityTypeDefinition::Category::Monster)
                continue;
            const double dx = other->getX() - x;
            const double dy = other->getY() - y;
            const double dz = other->getZ() - z;
            const double distSq = dx * dx + dy * dy + dz * dz;
            if (distSq < bestSq) {
                bestSq = distSq;
                best = {id, Math::Vec3d(other->getX(), other->getY(),
                                       other->getZ())};
            }
        }
        return best;
    };
    animalContext.damageEntity = [this](int entityId, float amount) {
        const auto it = animals_.find(entityId);
        if (it == animals_.end() || !it->second || it->second->isDead()) return;
        const auto* type = it->second->getType();
        if (!type || type->category != entity::EntityTypeDefinition::Category::Monster)
            return;
        it->second->damage(amount);
        // Java: killing a mob drops XP orbs worth MobEntity.experiencePoints.
        // Golem kills award directly when the player is close (no orb entity).
        if (it->second->isDead()) {
            const auto* killer = it->second->getType();
            if (killer &&
                killer->category == entity::EntityTypeDefinition::Category::Monster) {
                const double pdx = it->second->getX() - playerX_;
                const double pdy = it->second->getY() - playerY_;
                const double pdz = it->second->getZ() - playerZ_;
                if (pdx * pdx + pdy * pdy + pdz * pdz <= 20.0 * 20.0) {
                    const float xp = mobExperiencePoints(*killer);
                    if (xp > 0.0f) addExperience(xp);
                }
            }
        }
    };
    // Villager POI hooks for AcquireJobSiteGoal — animalsMutex_ held.
    animalContext.villagerNeedsJob = [this](int entityId) {
        return villagerNeedsJob(entityId);
    };
    animalContext.findJobSite = [this](double x, double y, double z, double maxDist) {
        return findJobSite(x, y, z, maxDist);
    };
    animalContext.claimJobSite = [this](int entityId, const Math::Vec3d& pos) {
        return claimJobSite(entityId, pos);
    };
    animalContext.setDoorOpen = [this](int x, int y, int z, bool open) {
        return setDoorOpenState(x, y, z, open);
    };
    // Hostile-mob hooks (Java MobEntity.attack / CreeperEntity.explode /
    // projectile throws). All run on the animal thread with
    // animalsMutex_ held — explodeAt re-locks animalsMutex_ internally,
    // so it must be deferred until advanceAnimalsToNow releases the lock
    // (calling it inline self-deadlocked the animal thread, freezing the
    // server mid-explosion and leaving the creeper corpse on the client).
    animalContext.explode = [this](double x, double y, double z, float power) {
        std::lock_guard<std::mutex> lock(explosionQueueMutex_);
        pendingExplosions_.push_back({x, y, z, power});
    };
    animalContext.shootProjectile = [this](const entity::ai::AiContext::ProjectileShot& shot) {
        PendingProjectile pending;
        pending.typeId = shot.typeId;
        pending.x = shot.x; pending.y = shot.y; pending.z = shot.z;
        pending.vx = shot.vx; pending.vy = shot.vy; pending.vz = shot.vz;
        pending.dimension = shot.dimension;
        pending.damage = shot.damage;
        pending.effectId = shot.effectId;
        pending.effectAmplifier = shot.effectAmplifier;
        pending.effectDurationTicks = shot.effectDurationTicks;
        pending.ownerId = shot.ownerId;
        pendingProjectiles_.push_back(pending);
    };
    // Java WitchEntity.throwPotion: spawn a potion ItemEntity with
    // thrown-potion flight in the witch's dimension; the existing
    // ItemEntity potion path applies the splash on landing.
    animalContext.splashPotion = [this](double x, double y, double z,
                                        double vx, double vy, double vz,
                                        const std::string& potionType,
                                        ::world::Dimension dimension) {
        const auto* potionDef =
            inventory::ItemRegistry::byIdentifier("minecraft:splash_potion");
        if (!potionDef) return;
        std::int32_t potionId;
        {
            std::lock_guard<std::mutex> lock(droppedItemsMutex_);
            potionId = nextDroppedItemId_++;
        }
        auto potion = std::make_shared<entity::ItemEntity>(
            potionId, potionDef->id, 1, x, y, z);
        potion->signalThrownPotion(vx, vy, vz, potionType, false);
        {
            std::lock_guard<std::mutex> lock(droppedItemsMutex_);
            droppedItems_.push_back({potion, dimension});
        }
        auto packet = std::make_shared<
            ::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
        packet->entityId = potionId;
        packet->itemId = potionDef->id;
        packet->count = 1;
        packet->x = x; packet->y = y; packet->z = z;
        packet->dimension = static_cast<int>(dimension);
        pendingEntitySpawnPackets_.push_back(std::move(packet));
    };
    animalContext.applyPlayerEffect = [this](int id, int amplifier,
                                             int durationTicks) {
        std::string msg;
        applyPlayerEffect(static_cast<effect::Id>(id), amplifier,
                          durationTicks, msg);
        sendEffectsUpdate();
    };
    // Java Entity.isAffectedByDaylight: overworld, day, sky exposed.
    animalContext.exposedToDaylight = [this](double x, double y, double z) {
        if (playerDimension_ != ::world::Dimension::Overworld ||
            !serverWorld_) return false;
        const std::int64_t tod = overworldTimeOfDay_ % 24000;
        // Java: daylight roughly timeOfDay in [0,12000) minus dawn edge.
        if (tod < 100 || tod > 12300) return false;
        // Sky exposure: no opaque block in the column above. Unloaded
        // frontier chunks count as opaque so undead don't phantom-burn
        // while their terrain is still streaming in.
        for (int by = static_cast<int>(std::floor(y)) + 2; by < 256; ++by) {
            std::uint16_t blockId = 0;
            if (!serverWorld_->getBlockIfLoaded(
                    static_cast<int>(std::floor(x)), by,
                    static_cast<int>(std::floor(z)), blockId))
                return false;
            const auto& def = block::Blocks::fromRawId(blockId);
            if (def.solid && !def.fluid) {
                const std::string& n = def.name;
                if (n.find("leaves") == std::string::npos &&
                    n.find("glass") == std::string::npos)
                    return false;
            }
        }
        return true;
    };
    // Java World.isDay for DrownedEntity.method_7012: day while the
    // overworld clock is outside the night window (~12500-23400).
    animalContext.isDaytime = [this]() -> bool {
        if (playerDimension_ != ::world::Dimension::Overworld)
            return false;
        const std::int64_t tod = overworldTimeOfDay_ % 24000;
        return tod < 12500 || tod > 23400;
    };
    // Java Entity.isTouchingWater for the player: water at feet or waist.
    animalContext.playerTouchingWater =
        [this, playerX, playerZ]() -> bool {
        if (!serverWorld_) return false;
        double y = 0.0;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            y = playerY_;
        }
        const auto wet = [&](double wy) {
            std::uint16_t id = 0;
            if (!serverWorld_->getBlockIfLoaded(
                    static_cast<int>(std::floor(playerX)),
                    static_cast<int>(std::floor(wy)),
                    static_cast<int>(std::floor(playerZ)), id))
                return false;
            const auto& name = block::Blocks::fromRawId(id).name;
            return name.find("water") != std::string::npos ||
                   name.find("bubble_column") != std::string::npos;
        };
        return wet(y) || wet(y + 0.9);
    };
    animalContext.getSlipperiness = [this](const Math::Box& box) -> float {
        if (!serverWorld_) return 0.6f;
        const double centerX = (box.x1 + box.x2) * 0.5;
        const double centerZ = (box.z1 + box.z2) * 0.5;
        const int blockY = static_cast<int>(std::floor(box.y1)) - 1;
        std::uint16_t blockId = 0;
        if (!serverWorld_->getBlockIfLoaded(
                static_cast<int>(std::floor(centerX)), blockY,
                static_cast<int>(std::floor(centerZ)), blockId))
            return 0.6f;
        return block::Blocks::fromRawId(blockId).slipperiness;
    };
    // Java MobEntity.checkDespawn: monsters despawn only while their
    // chunk is entity-ticking — instantly beyond 128 blocks from the
    // player, or with a 1/800 chance per tick between 32 and 128 blocks.
    // Animals and the dragon/crystals never despawn.
    std::vector<int> despawnNow;
    std::mt19937 despawnRng(std::random_device{}());
    std::uniform_int_distribution<int> despawnRoll(0, 799);
    for (int tick = 0; tick < ticks; ++tick) {
        // Quit joins this thread: a starved loop can owe up to 20 catch-up
        // ticks, and at the generation frontier each tick's collision
        // queries are expensive. Bail between ticks so shutdown waits for
        // at most one tick of work instead of the whole backlog.
        if (!animalThreadRunning_) break;
        for (auto& [entityId, animal] : animals_) {
            (void)entityId;
            if (!animal || animal->isDead()) continue;
            // Only the player's current dimension simulates (Java ticks
            // entities near players; entities elsewhere stay frozen).
            if (animal->getDimension() != playerDimension_) continue;
            const int animalChunkX = static_cast<int>(std::floor(animal->getX() / 16.0));
            const int animalChunkZ = static_cast<int>(std::floor(animal->getZ() / 16.0));
            const auto* type = animal->getType();
            // Java EnderCrystalEntity is a stationary decoration with no
            // movement AI — skip simulation so it stays on its spike cap.
            // Its tick() still runs though: with the End's dragon fight
            // live, an air cell at the crystal's own block position gets
            // AbstractFireBlock.getState (soul base -> soul_fire). The
            // sweep only reaches here for the player's dimension, so
            // serverWorld_ (and the context's get/setBlockId) is the
            // crystal's own world.
            if (type && type->identifier == "minecraft:ender_crystal") {
                if (animal->getDimension() == ::world::Dimension::End &&
                    animalContext.getBlockId && animalContext.setBlockId) {
                    const int bx = static_cast<int>(
                        std::floor(animal->getX()));
                    const int by = static_cast<int>(
                        std::floor(animal->getY()));
                    const int bz = static_cast<int>(
                        std::floor(animal->getZ()));
                    if (animalContext.getBlockId(bx, by, bz) ==
                        static_cast<std::uint16_t>(block::BlockId::AIR)) {
                        const auto& below = block::Blocks::fromRawId(
                            animalContext.getBlockId(bx, by - 1, bz));
                        const bool soulBase =
                            below.name == "minecraft:soul_sand" ||
                            below.name == "minecraft:soul_soil";
                        animalContext.setBlockId(bx, by, bz,
                            static_cast<std::uint16_t>(block::Blocks::getId(
                                soulBase ? "minecraft:soul_fire"
                                         : "minecraft:fire")));
                    }
                }
                continue;
            }
            const bool isDragon = type &&
                type->identifier == "minecraft:ender_dragon" &&
                animal->getDimension() == ::world::Dimension::End;
            // Fireballs are projectiles: they must keep flying even when
            // they leave the 2-chunk entity-tick radius mid-flight.
            const bool isFireball = type &&
                (type->identifier == "minecraft:small_fireball" ||
                 type->identifier == "minecraft:dragon_fireball");
            // Arrows/tridents are projectiles too — they must keep flying
            // even when they leave the entity-tick radius mid-flight, and
            // must never random-despawn (Java projectiles persist).
            const bool isArrow = type &&
                (type->identifier == "minecraft:arrow" ||
                 type->identifier == "minecraft:trident");
            // The dragon always ticks while the player is in the End —
            // it orbits the origin far from the (100,0) arrival point.
            if (!isDragon && !isFireball && !isArrow &&
                (std::abs(animalChunkX - playerChunkX) > tickChunkRadius ||
                 std::abs(animalChunkZ - playerChunkZ) > tickChunkRadius)) continue;
            if (isDragon) {
                // Dead dragons stay in animals_ for the 200-tick
                // updatePostDeath animation — the brain must not move
                // or re-damage the corpse (tickDragonDeathAnims does).
                if (!animal->isDead()) tickEnderDragon(entityId, *animal);
                continue;
            }
            if (type && type->category == entity::EntityTypeDefinition::Category::Monster &&
                type->identifier != "minecraft:ender_dragon" &&
                type->identifier != "minecraft:ender_crystal" &&
                type->identifier != "minecraft:small_fireball" &&
                type->identifier != "minecraft:dragon_fireball" &&
                type->identifier != "minecraft:arrow" &&
                type->identifier != "minecraft:trident") {
                const double mdx = animal->getX() - playerX;
                const double mdz = animal->getZ() - playerZ;
                const double md2 = mdx * mdx + mdz * mdz;
                if (md2 > 128.0 * 128.0 ||
                    (md2 > 32.0 * 32.0 && despawnRoll(despawnRng) == 0)) {
                    despawnNow.push_back(entityId);
                    continue;
                }
            }
            animal->tickWithCollision(animalContext.collides, animalContext);
            if (type && type->identifier == "minecraft:blaze") {
                tickBlazeAttack(entityId, *animal, animalContext);
            }
        }
    }
    // Java AreaEffectCloudEntity ticking: dragon-breath clouds deal
    // damage while the player stands inside (animalsMutex_ held).
    tickDragonBreathClouds();
    // Instantiate fireballs queued during the tick loops (inserting into
    // animals_ mid-iteration could rehash and invalidate the iterators).
    while (!pendingProjectiles_.empty()) {
        const PendingProjectile shot = pendingProjectiles_.front();
        pendingProjectiles_.pop_front();
        std::int32_t fireballId = 2000000000;
        while (animals_.find(fireballId) != animals_.end()) ++fireballId;
        std::shared_ptr<entity::PassiveAnimalEntity> projectile;
        if (shot.typeId == entity::EntityTypes::idForIdentifier(
                "minecraft:arrow") ||
            shot.typeId == entity::EntityTypes::idForIdentifier(
                "minecraft:trident")) {
            auto arrow = std::make_shared<entity::ArrowEntity>(
                shot.typeId, fireballId, shot.x, shot.y, shot.z);
            arrow->launch(shot.vx, shot.vy, shot.vz);
            arrow->setShot(shot.damage, shot.effectId, shot.effectAmplifier,
                           shot.effectDurationTicks, shot.ownerId);
            arrow->setEnchantData(shot.punch, shot.igniteTicks,
                                  shot.groupBonus, shot.loyaltyLevel,
                                  shot.returnItem, shot.hasReturnItem);
            projectile = std::move(arrow);
        } else {
            auto fireball = std::make_shared<entity::FireballEntity>(
                shot.typeId, fireballId, shot.x, shot.y, shot.z);
            fireball->launch(shot.vx, shot.vy, shot.vz);
            // Java DragonFireballEntity.onCollision: radius 3 growing to 7
            // over 600 ticks, Instant Damage amp 1 -> 6 dmg per application.
            if (shot.typeId == entity::EntityTypes::idForIdentifier(
                    "minecraft:dragon_fireball")) {
                fireball->onImpact = [this](double x, double y, double z) {
                    spawnDragonBreathCloud(x, y, z, 3.0f,
                                           (7.0f - 3.0f) / 600.0f, 600, 6.0f);
                };
            }
            projectile = std::move(fireball);
        }
        projectile->setDimension(shot.dimension);
        animals_.emplace(fireballId, std::move(projectile));
        auto packet = std::make_shared<
            ::network::packet::s2c::play::EntitySpawnS2CPacket>();
        packet->id = fireballId;
        packet->x = shot.x; packet->y = shot.y; packet->z = shot.z;
        packet->entityData = shot.typeId;
        packet->dimension = static_cast<int>(shot.dimension);
        pendingEntitySpawnPackets_.push_back(std::move(packet));
    }
    for (const int id : despawnNow) {
        if (animals_.erase(id) > 0) pendingEntityDespawns_.push_back(id);
    }
}



void IntegratedServer::animalLoop() {
    int chunkResyncCounter = 0;
    int entityResyncCounter = 0;
    int hostileSpawnCounter = 0;
    // Java PhantomSpawner.ticksUntilNextSpawn: attempts every
    // (60 + rand(60)) * 20 ticks = 60-120 s.
    int phantomSpawnCounter = 0;
    std::mt19937 phantomRng(std::random_device{}());
    std::uniform_int_distribution<int> phantomInterval(1200, 3600);
    while (animalThreadRunning_) {
        advanceAnimalsToNow();
        // Java EnderDragonFight.tick — spawn-state machine, dragon/crystal
        // checks, boss-bar membership. Runs after animalsMutex_ is
        // released; pillar explosions it queues drain below.
        tickDragonFight();
        ++timeSinceRestTicks_;  // Java TIME_SINCE_REST stat
        if (phantomSpawnCounter <= 0) {
            phantomSpawnCounter = phantomInterval(phantomRng);
            trySpawnPhantoms();
        } else {
            --phantomSpawnCounter;
        }
        // Deferred explosions (creeper fuse etc.): explodeAt locks
        // animalsMutex_ itself, so it can only run now that
        // advanceAnimalsToNow has released it.
        {
            std::deque<PendingExplosion> explosions;
            {
                std::lock_guard<std::mutex> lock(explosionQueueMutex_);
                explosions.swap(pendingExplosions_);
            }
            for (const auto& e : explosions) {
                if (e.noBlocks) explodeNoBlocks(e.x, e.y, e.z, e.power);
                else explodeAt(e.x, e.y, e.z, e.power);
            }
        }
        // Fluid/fire/block-change simulation runs for every loaded
        // dimension (Java ticks all server worlds), each tagged with its
        // own dimension so the client can route the updates.
        for (const auto& [world, dimension] : {
                std::pair<world::ServerWorld*, ::world::Dimension>{overworldWorld_.get(), ::world::Dimension::Overworld},
                std::pair<world::ServerWorld*, ::world::Dimension>{netherWorld_.get(), ::world::Dimension::Nether},
                std::pair<world::ServerWorld*, ::world::Dimension>{endWorld_.get(), ::world::Dimension::End}}) {
            if (!world) continue;
            if (world == serverWorld_) {
                std::lock_guard<std::mutex> playerLock(playerStateMutex_);
                world->setFluidTickCenter(playerX_, playerZ_);
            }
            world->tickFluids();
            world->tickFires();
            world->tickBlockTicks();
            // Fluid flow / reactions mutate world blocks without going
            // through the interact handlers — sync every change to the
            // client as block updates (Java sends chunk-section deltas).
            for (const auto& change : world->drainBlockChanges()) {
                sendBlockUpdate(change.x, change.y, change.z, change.block, dimension);
            }
        }
        tickPortalTravel();
        tickEndGateways();
        tickStructureEntitySpawns();
        tickUsingItem();
        tickPlayerVitals();
        tickStatusEffects();
        // Java ItemCooldownManager.update — once per server tick.
        tickItemCooldowns();
        tickFireworkRockets();
        tickWorldTime();
        tickAdvancementEnterBlock();
        pollAdvancementLocation();
        // Deferred SUMMONED_ENTITY triggers (Java fires them inside the
        // spawning entity's code — e.g. EnderDragonEntity.onSummoned).
        {
            std::string summoned;
            {
                std::lock_guard<std::mutex> lock(summonMutex_);
                summoned = std::move(pendingSummonedEntity_);
                pendingSummonedEntity_.clear();
            }
            if (!summoned.empty()) {
                server::advancement::TriggerContext sctx =
                    advancementContext();
                sctx.entityType = summoned;
                fireAdvancements("summoned_entity", sctx);
            }
        }
        // Java Entity.updateKilledAdvancementCriterion: a player killed by
        // an entity fires entity_killed_player on their own tracker with
        // the killer as the 'entity' predicate target.
        {
            int attackerId = -1;
            double ax = 0, ay = 0, az = 0;
            {
                std::lock_guard<std::mutex> lock(playerStateMutex_);
                if (playerVitals_.health <= 0.0f && pendingAttackerId_ >= 0) {
                    attackerId = pendingAttackerId_;
                    ax = pendingAttackerX_; ay = pendingAttackerY_;
                    az = pendingAttackerZ_;
                    pendingAttackerId_ = -1;
                }
            }
            if (attackerId >= 0) {
                std::string killerType;
                {
                    std::lock_guard<std::mutex> alock(animalsMutex_);
                    if (const auto it = animals_.find(attackerId);
                        it != animals_.end() && it->second) {
                        if (const auto* t = it->second->getType())
                            killerType = t->identifier;
                    }
                }
                server::advancement::TriggerContext ctx = advancementContext();
                ctx.entityType = killerType;
                ctx.entityDx = ax - ctx.x;
                ctx.entityDy = ay - ctx.y;
                ctx.entityDz = az - ctx.z;
                fireAdvancements("entity_killed_player", ctx);
            }
        }
        {
            // Java ServerPlayerEntity.tick -> advancementTracker.sendUpdate.
            std::lock_guard<std::recursive_mutex> lock(advancementsMutex_);
            if (networkHandler_)
                advancements_.sendUpdate(*networkHandler_);
        }
        tickDroppedItems();
        tickExperienceOrbs();
        tickDragonDeathAnims();
        tickMobSpawners();
        // Java SpawnHelper cadence: a few spawn attempts around the
        // player every ~0.5 s (20 TPS loop, 10 iterations).
        if (++hostileSpawnCounter >= 10) {
            hostileSpawnCounter = 0;
            trySpawnOverworldHostiles();
        }
        tickPressurePlates();
        tickFurnaces();
        tickBrewingStands();
        // Redstone: feed every authoritative block write into the engine,
        // then advance its scheduled ticks once per 50 ms iteration.
        initRedstoneEngine();
        if (redstone_) {
            for (const auto& [world, dimension] : {
                    std::pair<world::ServerWorld*, ::world::Dimension>{overworldWorld_.get(), ::world::Dimension::Overworld},
                    std::pair<world::ServerWorld*, ::world::Dimension>{netherWorld_.get(), ::world::Dimension::Nether},
                    std::pair<world::ServerWorld*, ::world::Dimension>{endWorld_.get(), ::world::Dimension::End}}) {
                if (!world) continue;
                for (const auto& np : world->drainRedstoneNotifies())
                    redstone_->onBlockChanged(dimension, np.x, np.y, np.z);
            }
            redstone_->tick();
        }
        broadcastAnimalPositions();
        // Entity respawn every ~4s (80 iterations at 50ms): entities that
        // entered the 160-block spawn radius since join — or whose spawn
        // packet raced a dimension switch — get re-announced. The client
        // dedupes by entity id, so this only fills actual gaps.
        if (++entityResyncCounter >= 80) {
            entityResyncCounter = 0;
            resendEntitiesForDimension(playerDimension_);
        }
        // Chunk resync every ~1s (20 iterations at 50ms): re-run the chunk
        // request around the player so any chunk the client is missing —
        // dropped packet, teleports, fast movement — is regenerated and
        // resent. sentChunks_ dedupes, so this only fills actual gaps.
        if (++chunkResyncCounter >= 20) {
            chunkResyncCounter = 0;
            double sx = 0.0, sz = 0.0;
            {
                std::lock_guard<std::mutex> playerLock(playerStateMutex_);
                sx = playerX_;
                sz = playerZ_;
            }
            requestChunksAroundPlayer(sx, sz, lastViewDistance_);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
}



void IntegratedServer::broadcastAnimalPositions() {
    if (!networkHandler_) return;
    double playerX = 0.0;
    double playerZ = 0.0;
    int playerChunkX = 0;
    int playerChunkZ = 0;
    {
        std::lock_guard<std::mutex> playerLock(playerStateMutex_);
        playerX = playerX_;
        playerZ = playerZ_;
        playerChunkX = static_cast<int>(std::floor(playerX / 16.0));
        playerChunkZ = static_cast<int>(std::floor(playerZ / 16.0));
    }
    // Only animals inside the tick radius can move, so only they need
    // position updates.
    constexpr int broadcastChunkRadius = 2;
    std::vector<std::shared_ptr<::network::packet::s2c::play::EntityPositionS2CPacket>> packets;
    {
        std::lock_guard<std::mutex> animalsLock(animalsMutex_);
        packets.reserve(animals_.size());
        for (const auto& [entityId, animal] : animals_) {
            if (!animal || animal->isDead()) continue;
            if (animal->getDimension() != playerDimension_) continue;
            const auto* type = animal->getType();
            const bool isFightEntity = type &&
                (type->identifier == "minecraft:ender_dragon" ||
                 type->identifier == "minecraft:ender_crystal");
            const int animalChunkX = static_cast<int>(std::floor(animal->getX() / 16.0));
            const int animalChunkZ = static_cast<int>(std::floor(animal->getZ() / 16.0));
            // Fight entities broadcast across the whole island like
            // Java's boss — no chunk-radius cutoff.
            const int radius = isFightEntity ? 1000 : broadcastChunkRadius;
            if (std::abs(animalChunkX - playerChunkX) > radius ||
                std::abs(animalChunkZ - playerChunkZ) > radius) continue;
            auto packet = std::make_shared<::network::packet::s2c::play::EntityPositionS2CPacket>();
            packet->id = entityId;
            packet->x = animal->getX();
            packet->y = animal->getY();
            packet->z = animal->getZ();
            packet->yaw = animal->getYaw();
            packet->pitch = animal->getPitch();
            packet->onGround = animal->isOnGround();
            packet->swell = animal->getSwellProgress();
            packets.push_back(std::move(packet));
        }
    }
    std::deque<int> despawnIds;
    std::deque<std::shared_ptr<::network::Packet>> spawnPackets;
    {
        std::lock_guard<std::mutex> animalsLock(animalsMutex_);
        despawnIds.swap(pendingEntityDespawns_);
        spawnPackets.swap(pendingEntitySpawnPackets_);
    }
    // Dropped items reuse EntityPositionS2CPacket with ids >= kDroppedItemIdBase.
    // Only items in the player's current dimension are broadcast. Java's
    // item tracking range is ~64 blocks; updates are skipped while the
    // item isn't moving so settled loot doesn't flood the client.
    constexpr int itemBroadcastChunkRadius = 4;
    {
        std::lock_guard<std::mutex> itemsLock(droppedItemsMutex_);
        for (const auto& entry : droppedItems_) {
            if (entry.dimension != playerDimension_) continue;
            const auto& item = entry.item;
            const int itemChunkX = static_cast<int>(std::floor(item->getX() / 16.0));
            const int itemChunkZ = static_cast<int>(std::floor(item->getZ() / 16.0));
            if (std::abs(itemChunkX - playerChunkX) > itemBroadcastChunkRadius ||
                std::abs(itemChunkZ - playerChunkZ) > itemBroadcastChunkRadius) continue;
            // Every packet round-trips the in-memory bridge synchronously
            // on this thread — a blast can leave hundreds of items moving
            // at once, so update positions on a 10 Hz cadence. The client
            // eases toward each target anyway, so the halved rate is
            // invisible.
            if ((item->getItemAge() & 1) != 0) continue;
            if (!item->consumeNetPositionUpdate()) continue;
            auto packet = std::make_shared<::network::packet::s2c::play::EntityPositionS2CPacket>();
            packet->id = item->getId();
            packet->x = item->getX();
            packet->y = item->getY();
            packet->z = item->getZ();
            packet->yaw = 0.0f;
            packet->pitch = 0.0f;
            packet->onGround = item->isOnGround();
            packets.push_back(std::move(packet));
        }
    }
    if (packets.empty() && despawnIds.empty() && spawnPackets.empty()) return;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (!networkHandler_) return;
    for (const auto& packet : packets) {
        networkHandler_->sendPacket(packet);
    }
    for (const auto& packet : spawnPackets) {
        networkHandler_->sendPacket(packet);
    }
    for (const int entityId : despawnIds) {
        auto despawn = std::make_shared<::network::packet::s2c::play::EntityDespawnS2CPacket>();
        despawn->entityId = entityId;
        networkHandler_->sendPacket(despawn);
    }
}

bool IntegratedServer::tryHorseInteract(int entityId, int hand, int type,
                                        double playerX, double playerY,
                                        double playerZ,
                                        ::world::Dimension playerDim,
                                        double reachSq, bool& outMount) {
    outMount = false;
    // INTERACT_AT (type 2) is a no-op: HorseEntity doesn't override
    // interactAt, so Java's server ignores it.
    if (type == 2 || !networkHandler_) return false;
    entity::HorseEntity* horse = nullptr;
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        const auto found = animals_.find(entityId);
        if (found != animals_.end() && found->second &&
            !found->second->isDead() &&
            found->second->getDimension() == playerDim) {
            auto* candidate =
                dynamic_cast<entity::HorseEntity*>(found->second.get());
            if (candidate) {
                const double dx = candidate->getX() - playerX;
                const double dy = candidate->getY() - playerY;
                const double dz = candidate->getZ() - playerZ;
                if (dx * dx + dy * dy + dz * dz <= reachSq)
                    horse = candidate;
            }
        }
    }
    if (!horse) return false;
    // Resolve the held stack for the interact hand.
    inventory::ItemStack held;
    int heldIndex = -1;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        if (hand == 1) {
            held = playerInventory_.offHand[0];
            heldIndex = inventory::PlayerInventory::OFFHAND_INDEX;
        } else {
            const int slot = playerInventory_.getSelectedSlot();
            if (slot >= 0 &&
                slot < inventory::PlayerInventory::MAIN_SIZE) {
                held = playerInventory_.main[slot];
                heldIndex = slot;
            }
        }
    }
    std::string heldName;
    if (!held.isEmpty()) {
        if (const auto* def = inventory::ItemRegistry::byId(held.item))
            heldName = def->identifier;
    }
    const bool creative = networkHandler_->gameModeId() == 1;
    auto consumeHeld = [&]() {
        if (creative || heldIndex < 0) return;
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        inventory::ItemStack updated = held;
        --updated.count;
        if (updated.count <= 0 || updated.item <= 0)
            updated = inventory::ItemStack{};
        playerInventory_.setSlotByIndex(heldIndex, updated);
        sendInventorySync();
    };
    auto sendHorseVariant = [&]() {
        std::string variant;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            variant = horse->getVariant();
        }
        auto packet = std::make_shared<
            ::network::packet::s2c::play::EntityVariantS2CPacket>();
        packet->entityId = entityId;
        packet->variant = variant;
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(packet);
    };
    // Java: saddle only equips while unsaddled; the click is consumed
    // either way (falls through to mount below when the horse is already
    // saddled). Llamas/trader llamas can't be saddled in Java
    // (AbstractDonkeyEntity uses chests instead).
    const auto* interactType = horse->getType();
    const bool isLlama = interactType &&
        (interactType->identifier == "minecraft:llama" ||
         interactType->identifier == "minecraft:trader_llama");
    if (heldName == "minecraft:saddle" && !horse->isSaddled() && !isLlama) {
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            horse->setSaddled(true);
        }
        consumeHeld();
        sendHorseVariant();
        return true;
    }
    // Java HorseArmorItem.canEquip: only HorseEntity (not donkeys/mules/
    // llamas) wears armor, one piece at a time.
    const bool plainHorse = interactType &&
        interactType->identifier == "minecraft:horse";
    if (plainHorse && horse->getArmorItemId() == 0 &&
        heldName.size() >= 12 &&
        heldName.compare(heldName.size() - 12, 12, "_horse_armor") == 0) {
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            horse->setArmorItemId(held.item);
        }
        consumeHeld();
        sendHorseVariant();
        return true;
    }
    // Saddled -> mount (Java startRiding), debounced like boats.
    if (horse->isSaddled()) {
        const auto now = std::chrono::steady_clock::now();
        auto& last = boatInteractCooldown_[entityId];
        if (last.time_since_epoch().count() == 0 ||
            now - last >= std::chrono::milliseconds(500)) {
            last = now;
            outMount = true;
        }
    }
    return true;
}



namespace {

// Sky exposure for spawn light checks — same approximation as the
// exposedToDaylight hook: no opaque non-fluid block (leaves/glass
// excluded) above the cell means skylight reaches it.
bool skyExposedAt(world::ServerWorld& w, int x, int y, int z) {
    for (int by = y + 2; by < 256; ++by) {
        std::uint16_t id = 0;
        if (!w.getBlockIfLoaded(x, by, z, id)) return true;
        const auto& def = block::Blocks::fromRawId(id);
        if (def.solid && !def.fluid) {
            const std::string& n = def.name;
            if (n.find("leaves") == std::string::npos &&
                n.find("glass") == std::string::npos)
                return false;
        }
    }
    return true;
}

} // namespace

void IntegratedServer::trySpawnOverworldHostiles() {
    if (playerDimension_ != ::world::Dimension::Overworld || !serverWorld_)
        return;
    if (!::server::command::GameRule::getBool("doMobSpawning", true)) return;
    // Java: no natural spawning at all in debug worlds.
    if (::world::activeIsDebugWorld()) return;

    double px = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        pz = playerZ_;
    }
    // Same daylight window as exposedToDaylight: [100,12300] is day.
    const std::int64_t tod =
        ((overworldTimeOfDay_ % 24000) + 24000) % 24000;
    const bool night = tod < 100 || tod > 12300;

    const auto idOf = [](const char* name) {
        return entity::EntityTypes::registry().getId(name);
    };
    const int zombieId = idOf("minecraft:zombie");
    const int skeletonId = idOf("minecraft:skeleton");
    const int creeperId = idOf("minecraft:creeper");
    const int spiderId = idOf("minecraft:spider");
    const int huskId = idOf("minecraft:husk");
    const int strayId = idOf("minecraft:stray");
    const int witchId = idOf("minecraft:witch");
    const int slimeId = idOf("minecraft:slime");
    const int drownedId = idOf("minecraft:drowned");
    if (zombieId < 0 || skeletonId < 0 || creeperId < 0 || spiderId < 0)
        return;

    // Java monster cap approximation: skip the cycle when the area is
    // already saturated (despawn rules thin out beyond 128 blocks).
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        int nearby = 0;
        for (const auto& [id, animal] : animals_) {
            (void)id;
            if (!animal || animal->isDead() ||
                animal->getDimension() != ::world::Dimension::Overworld)
                continue;
            const auto* type = animal->getType();
            if (!type ||
                type->category != entity::EntityTypeDefinition::Category::Monster ||
                type->identifier == "minecraft:ender_dragon")
                continue;
            const double dx = animal->getX() - px;
            const double dz = animal->getZ() - pz;
            if (dx * dx + dz * dz <= 128.0 * 128.0) ++nearby;
        }
        if (nearby >= 24) return;
    }

    std::mt19937 rng(static_cast<std::uint32_t>(
        std::chrono::steady_clock::now().time_since_epoch().count()) ^
        static_cast<std::uint32_t>(px * 31.0) ^
        static_cast<std::uint32_t>(pz * 57.0));
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    std::uniform_int_distribution<int> yawDist(0, 360);

    // Java OverworldBiome MONSTER weights (same table the old chunk-gen
    // spawner used); biome flags and the slime-chunk test are evaluated
    // per attempt at the spawn position.
    struct Entry { int typeId; int weight; };
    std::vector<Entry> baseTable = {
        {zombieId, 24}, {skeletonId, 20}, {creeperId, 20}, {spiderId, 15},
    };

    constexpr std::uint16_t kAir =
        static_cast<std::uint16_t>(block::BlockId::AIR);
    for (int attempt = 0; attempt < 3; ++attempt) {
        const double angle = unit(rng) * 6.283185307179586;
        const double distBlocks = 24.0 + unit(rng) * 40.0;  // 24-64
        const int wx = static_cast<int>(std::floor(
            px + std::cos(angle) * distBlocks));
        const int wz = static_cast<int>(std::floor(
            pz + std::sin(angle) * distBlocks));

        const std::string biomeName =
            biomeLookup_ ? biomeLookup_(wx, wz).name : std::string();
        // Java mushroom fields biomes have an empty MONSTER spawn list —
        // the island only spawns mooshrooms/bats, never hostiles.
        if (biomeName.find("mushroom") != std::string::npos) continue;
        const bool desert = biomeName.find("desert") != std::string::npos;
        const bool frozen = biomeName.find("ice") != std::string::npos ||
                            biomeName.find("snow") != std::string::npos ||
                            biomeName.find("frozen") != std::string::npos;
        const bool swamp = biomeName.find("swamp") != std::string::npos;
        const bool waterBiome =
            biomeName.find("ocean") != std::string::npos ||
            biomeName.find("river") != std::string::npos;

        std::vector<Entry> table = baseTable;
        if (huskId >= 0 && desert) table.push_back({huskId, 12});
        if (strayId >= 0 && frozen) table.push_back({strayId, 12});
        if (witchId >= 0 && swamp) table.push_back({witchId, 5});
        const int schunkX = static_cast<int>(std::floor(wx / 16.0));
        const int schunkZ = static_cast<int>(std::floor(wz / 16.0));
        if (slimeId >= 0 &&
            (swamp || entity::isSlimeChunk(worldSeed_, schunkX, schunkZ)))
            table.push_back({slimeId, swamp ? 8 : 12});
        int totalWeight = 0;
        for (const auto& e : table) totalWeight += e.weight;
        if (totalWeight <= 0) continue;

        // Topmost non-air cell in the column (loaded chunks only —
        // spawn positions this close to the player are always loaded).
        // Scan the full 256-block height: mountains exceed y=127, and
        // capping the scan there finds rock *inside* the mountain,
        // which then reads as "dark" and spawns mobs in daylight.
        // Leaves are transparent here like in skyExposedAt, so columns
        // under a canopy resolve to the real ground below.
        int surfaceY = -1;
        bool topWater = false;
        bool blocked = false;
        for (int y = 255; y >= 4; --y) {
            std::uint16_t id = 0;
            if (!serverWorld_->getBlockIfLoaded(wx, y, wz, id)) {
                blocked = true;
                break;
            }
            if (id == kAir) continue;
            const std::string& name = block::Blocks::fromRawId(id).name;
            if (name.find("leaves") != std::string::npos) continue;
            if (name == "minecraft:water") { topWater = true; surfaceY = y; }
            else if (name != "minecraft:lava")
                surfaceY = y;
            break;
        }
        if (blocked || surfaceY < 0) continue;

        double spawnX = wx + 0.5;
        double spawnY = 0.0;
        double spawnZ = wz + 0.5;
        int typeId = -1;
        int mobSize = 0;

        if (topWater) {
            // Java drowned spawn in oceans/rivers; anything else on a
            // water column has no footing. Same light rule as land
            // mobs: sky-exposed water needs night (ice cover counts as
            // cover, like Java's reduced light under packed ice).
            if (drownedId < 0 || !waterBiome || unit(rng) >= 0.65)
                continue;
            if (skyExposedAt(*serverWorld_, wx, surfaceY, wz) && !night)
                continue;
            typeId = drownedId;
            spawnY = static_cast<double>(surfaceY) + 0.5;
        } else {
            // ~35% of attempts probe a random underground Y for cave
            // spawns; the rest take the surface.
            bool cave = unit(rng) < 0.35 && surfaceY > 12;
            int feetY = surfaceY + 1;
            if (cave) {
                feetY = 4 + static_cast<int>(unit(rng) *
                                             (surfaceY - 8));
                std::uint16_t below = 0, feet = 0, head = 0;
                const bool ok =
                    serverWorld_->getBlockIfLoaded(wx, feetY - 1, wz, below) &&
                    serverWorld_->getBlockIfLoaded(wx, feetY, wz, feet) &&
                    serverWorld_->getBlockIfLoaded(wx, feetY + 1, wz, head) &&
                    below != kAir && feet == kAir && head == kAir &&
                    !skyExposedAt(*serverWorld_, wx, feetY, wz);
                if (!ok) continue;
            } else {
                // Surface spawn: feet and head must be passable. With
                // leaves treated as transparent above, feetY can land
                // inside a leaf canopy — leaves are fine (Java mobs
                // spawn under trees), solid blocks are not.
                std::uint16_t feet = 0, head = 0;
                if (!serverWorld_->getBlockIfLoaded(wx, feetY, wz, feet) ||
                    !serverWorld_->getBlockIfLoaded(wx, feetY + 1, wz, head))
                    continue;
                const auto& feetDef = block::Blocks::fromRawId(feet);
                const auto& headDef = block::Blocks::fromRawId(head);
                const auto passable = [](const block::BlockDefinition& d,
                                         std::uint16_t id) {
                    if (id == kAir) return true;
                    return d.name.find("leaves") != std::string::npos ||
                           !d.solid;
                };
                if (!passable(feetDef, feet) || !passable(headDef, head))
                    continue;
            }
            // Java SpawnRestriction light check: sky-exposed cells need
            // night; covered cells (caves, overhangs) are dark anytime.
            if (skyExposedAt(*serverWorld_, wx, feetY, wz) && !night)
                continue;
            spawnY = static_cast<double>(feetY);
            int roll = static_cast<int>(unit(rng) * totalWeight);
            for (const auto& e : table) {
                roll -= e.weight;
                if (roll < 0) { typeId = e.typeId; break; }
            }
            if (typeId < 0) typeId = table.front().typeId;
            if (typeId == slimeId)
                mobSize = 1 + static_cast<int>(unit(rng) * 3.0);
        }

        // Phantom spawning is handled by trySpawnPhantoms() — Java's
        // separate PhantomSpawner with insomnia/darkness/sky gates,
        // not the regular monster cycle.
        if (typeId < 0) continue;

        // Above the chunk-hash id range (max ~2.07e9) so dynamic spawns
        // can never collide with a deterministic chunk-gen entity id.
        int entityId = 2100000000;
        std::shared_ptr<entity::PassiveAnimalEntity> animal;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            while (animals_.find(entityId) != animals_.end()) ++entityId;
            animal = ::entity::EntityTypes::createEntity(
                typeId, entityId, spawnX, spawnY, spawnZ);
            animal->setDimension(::world::Dimension::Overworld);
            animal->setPosition(spawnX, spawnY, spawnZ, 0.0f, 0.0f);
            if (mobSize > 0) {
                animal->setMobSize(mobSize);
                animal->setVariant(std::to_string(mobSize));
            }
            animals_.emplace(entityId, std::move(animal));
            auto packet = std::make_shared<EntitySpawnS2CPacket>();
            packet->id = entityId;
            packet->entityData = typeId;
            packet->x = spawnX; packet->y = spawnY; packet->z = spawnZ;
            packet->dimension = 0;
            pendingEntitySpawnPackets_.push_back(std::move(packet));
            if (mobSize > 0) {
                auto variant = std::make_shared<EntityVariantS2CPacket>();
                variant->entityId = entityId;
                variant->variant = std::to_string(mobSize);
                pendingEntitySpawnPackets_.push_back(std::move(variant));
            }
        }
    }
}

void IntegratedServer::trySpawnPhantoms() {
    // Java world/gen/PhantomSpawner.spawn: phantoms only appear for
    // players who haven't slept in ~3 days, in darkness, with sky
    // visible above sea level — never during the day.
    if (playerDimension_ != ::world::Dimension::Overworld || !serverWorld_)
        return;
    if (!::server::command::GameRule::getBool("doMobSpawning", true)) return;
    if (::world::activeIsDebugWorld()) return;
    if (difficulty_.load() == 0) return;  // peaceful: no monster spawns

    const std::int64_t tod =
        ((overworldTimeOfDay_ % 24000) + 24000) % 24000;
    // Java ambientDarkness >= 5 — deep night/darkness only.
    if (tod >= 100 && tod <= 12300) return;

    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    // Java: skip when below sea level or sky not visible at the player.
    if (py < 63.0) return;
    if (!skyExposedAt(*serverWorld_,
                      static_cast<int>(std::floor(px)),
                      static_cast<int>(std::floor(py)),
                      static_cast<int>(std::floor(pz))))
        return;

    std::mt19937 rng(static_cast<std::uint32_t>(
        std::chrono::steady_clock::now().time_since_epoch().count()) ^
        static_cast<std::uint32_t>(px * 31.0) ^
        static_cast<std::uint32_t>(pz * 57.0));
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    std::uniform_int_distribution<int> heightDist(0, 14);
    std::uniform_int_distribution<int> offsetDist(-10, 10);

    // Java insomnia check: j = clamp(TIME_SINCE_REST, 1, MAX);
    // spawn only when random.nextInt(j) >= 72000 — i.e. the player has
    // been awake longer than ~3 in-game days (72000 ticks).
    const std::int64_t j = std::max<std::int64_t>(timeSinceRestTicks_, 1);
    if (j <= 72000) return;
    if (unit(rng) * static_cast<double>(j) < 72000.0) return;

    const int phantomId =
        entity::EntityTypes::registry().getId("minecraft:phantom");
    if (phantomId < 0) return;

    // Java: spawn 1 + nextInt(globalDifficulty.id + 1) phantoms at
    // playerPos.up(20 + nextInt(15)).east(-10 + nextInt(21))
    // .south(-10 + nextInt(21)).
    const int count = 1 + static_cast<int>(unit(rng) *
        static_cast<double>(difficulty_.load() + 1));
    const int spawnY = static_cast<int>(std::floor(py)) + 20 + heightDist(rng);
    const int spawnX = static_cast<int>(std::floor(px)) + offsetDist(rng);
    const int spawnZ = static_cast<int>(std::floor(pz)) + offsetDist(rng);

    // Java isClearForSpawn: the target cell must be passable.
    std::uint16_t cell = 0;
    if (!serverWorld_->getBlockIfLoaded(spawnX, spawnY, spawnZ, cell))
        return;
    const auto& cellDef = block::Blocks::fromRawId(cell);
    if (cellDef.solid && !cellDef.fluid) return;

    std::uniform_int_distribution<int> yawDist(0, 360);
    for (int i = 0; i < count; ++i) {
        int entityId = 2100000000;
        std::shared_ptr<entity::PassiveAnimalEntity> animal;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            while (animals_.find(entityId) != animals_.end()) ++entityId;
            animal = ::entity::EntityTypes::createEntity(
                phantomId, entityId,
                spawnX + 0.5, spawnY + 0.5, spawnZ + 0.5);
            if (!animal) break;
            animal->setDimension(::world::Dimension::Overworld);
            animal->setPosition(spawnX + 0.5, spawnY + 0.5, spawnZ + 0.5,
                                static_cast<float>(yawDist(rng)), 0.0f);
            animals_.emplace(entityId, std::move(animal));
            auto packet = std::make_shared<EntitySpawnS2CPacket>();
            packet->id = entityId;
            packet->entityData = phantomId;
            packet->x = spawnX + 0.5; packet->y = spawnY + 0.5;
            packet->z = spawnZ + 0.5;
            packet->dimension = 0;
            pendingEntitySpawnPackets_.push_back(std::move(packet));
        }
    }
}

void IntegratedServer::spawnAnimalByType(::world::Dimension dimension,
                                         const std::string& identifier,
                                         double x, double y, double z) {
    const int typeId = ::entity::EntityTypes::idForIdentifier(identifier);
    if (typeId < 0) return;
    int id = 2000000000;
    std::string horseVariant;
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        while (animals_.count(id)) ++id;
        auto animal = ::entity::EntityTypes::createEntity(
            typeId, id, x, y, z);
        animal->setDimension(dimension);
        animal->setPosition(x, y, z, 0.0f, 0.0f);
        // Java HorseEntity rolls colour/markings into VARIANT — /summon
        // and spawn eggs land here, so roll when unset and ship it on
        // the variant channel like the chunk-spawn path does.
        if (auto* horse =
                dynamic_cast<::entity::HorseEntity*>(animal.get())) {
            if (horse->getVariant().empty()) {
                horse->setVariant(
                    std::to_string(::entity::HorseEntity::rollVariantInt(
                                       horse->getRandom())) +
                    "/0/0");
                horse->parseVariantFields();
                horseVariant = horse->getVariant();
            }
        }
        animals_.emplace(id, std::move(animal));
    }
    if (!networkHandler_) return;
    auto packet = std::make_shared<
        ::network::packet::s2c::play::EntitySpawnS2CPacket>();
    packet->id = id;
    packet->entityData = typeId;
    packet->x = x; packet->y = y; packet->z = z;
    packet->dimension = static_cast<int>(dimension);
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
    if (!horseVariant.empty()) {
        auto variant = std::make_shared<
            ::network::packet::s2c::play::EntityVariantS2CPacket>();
        variant->entityId = id;
        variant->variant = horseVariant;
        networkHandler_->sendPacket(variant);
    }
}

void IntegratedServer::tickStructureEntitySpawns() {
    const auto pending = ::world::drainStructureEntitySpawns();
    for (const auto& spawn : pending) spawnStructureEntity(spawn);
}

void IntegratedServer::spawnStructureEntity(
        const ::world::PendingEntitySpawn& spawn) {
    const int typeId = ::entity::EntityTypes::idForIdentifier(spawn.type);
    if (typeId < 0) return;
    // Client ItemFrameEntity.setFacingFromAngles decodes the Java spawn
    // packet's yaw/pitch bytes: horizontal facings are yaw = index*90
    // (byte-scaled x256/360), vertical facings pitch = +-90.
    int yawByte = 0;
    int pitchByte = 0;
    switch (spawn.facing) {
        case 0: pitchByte = 64; break;    // down  (+90 deg)
        case 1: pitchByte = -64; break;   // up    (-90 deg)
        case 2: yawByte = 128; break;     // north (180 deg)
        case 3: yawByte = 0; break;       // south (0 deg)
        case 4: yawByte = 64; break;      // west  (90 deg)
        case 5: yawByte = 192; break;     // east  (270 deg)
        default: break;
    }
    int entityId = 2100000000; // 2.2e9 overflows int32 — stay under 2^31-1
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        while (animals_.count(entityId)) ++entityId;
        auto animal = ::entity::EntityTypes::createEntity(
            typeId, entityId, spawn.x, spawn.y, spawn.z);
        animal->setDimension(
            static_cast<::world::Dimension>(spawn.dimension));
        animal->setPosition(spawn.x, spawn.y, spawn.z, 0.0f, 0.0f);
        if (!spawn.variant.empty()) animal->setVariant(spawn.variant);
        if (auto* frame =
                dynamic_cast<entity::ItemFrameEntity*>(animal.get())) {
            // setFacing recomputes the entity position from the
            // attachment cell (marker pos) like Java's ctor.
            frame->setFacing(spawn.facing);
            if (!spawn.item.empty()) {
                if (const auto* def =
                        inventory::ItemRegistry::byIdentifier(spawn.item))
                    frame->setHeldItem(def->id, 1, -1);
            }
        }
        animals_.emplace(entityId, std::move(animal));
    }
    if (!networkHandler_) return;
    auto packet = std::make_shared<
        ::network::packet::s2c::play::EntitySpawnS2CPacket>();
    packet->id = entityId;
    packet->x = spawn.x;
    packet->y = spawn.y;
    packet->z = spawn.z;
    packet->entityData = typeId;
    packet->dimension = spawn.dimension;
    packet->yaw = yawByte;
    packet->pitch = pitchByte;
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(packet);
        if (!spawn.variant.empty()) {
            auto variant = std::make_shared<
                ::network::packet::s2c::play::EntityVariantS2CPacket>();
            variant->entityId = entityId;
            variant->variant = spawn.variant;
            networkHandler_->sendPacket(variant);
        }
        // Java sends the frame's ITEM_STACK/ROTATION tracked data with
        // the spawn; our equivalent is the frame update packet.
        if (!spawn.item.empty()) {
            if (const auto* def =
                    inventory::ItemRegistry::byIdentifier(spawn.item)) {
                auto update = std::make_shared<
                    ::network::packet::s2c::play::ItemFrameUpdateS2CPacket>();
                update->entityId = entityId;
                update->itemId = def->id;
                update->count = 1;
                update->mapId = -1;
                update->rotation = 0;
                networkHandler_->sendPacket(update);
            }
        }
    }
}

} // namespace server
