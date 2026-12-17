#include "server/IntegratedServer.h"
#include "server/IntegratedServerInternal.h"
#include "server/IntegratedServerInternal.h"
#include "entity/EntityType.h"
#include "util/text/TextPackage.h"
#include "entity/EndCrystalEntity.h"
#include "entity/FireballEntity.h"
#include "enchantment/Enchantment.h"
#include "item/Item.h"
#include "item/FoodItem.h"
#include "item/PotionBrewing.h"
#include "item/PotionUtil.h"
#include "util/Logger.h"
#include "server/command/LocateCommand.h"
#include "server/command/BlockNames.h"
#include "block/BlockClass.h"
#include "network/PacketByteBuf.h"
#include "network/packet/ChunkDataS2CPacket.h"
#include "network/packet/BlockUpdateS2CPacket.h"
#include "network/packet/EntityDamageS2CPacket.h"
#include "network/packet/EntityDespawnS2CPacket.h"
#include "network/packet/ContainerSlotUpdateS2CPacket.h"
#include "network/packet/ContainerPropertyUpdateS2CPacket.h"
#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/packet/TeleportEntityS2CPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/PlayerInteractItemC2SPacket.h"
#include "network/packet/UpdateHealthS2CPacket.h"
#include "network/packet/PlayerKnockbackS2CPacket.h"
#include "network/packet/EntityVelocityS2CPacket.h"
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
#include "network/packet/EntityEmoteS2CPacket.h"
#include "network/packet/StatusEffectsS2CPacket.h"
#include "network/packet/EntityStatusS2CPacket.h"
#include "network/packet/PlayerAbilitiesS2CPacket.h"
#include "village/PointOfInterest.h"
#include "network/packet/CraftingCursorS2CPacket.h"
#include "network/packet/ExplosionS2CPacket.h"
#include "network/packet/WorldTimeUpdateS2CPacket.h"
#include "world/ChestLoot.h"
#include "world/LootTables.h"
#include "world/RecipeManager.h"
#include "world/structure/StructureBootstrap.h"
#include "world/structure/StructureManager.h"
#include "world/gen/BiomeRegistry.h"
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


// Java PlayerEntity.getNextLevelExperience: XP needed to go from `level`
// to `level + 1` (piecewise 2n+7 / 5n-38 / 9n-158).
int IntegratedServer::nextLevelExperience(int level) {
    if (level >= 30) return 112 + (level - 30) * 9;
    if (level >= 15) return 37 + (level - 15) * 5;
    return 7 + level * 2;
}



// Java PlayerEntity.addExperience: progress is a fraction of the
// current level's requirement; level-ups carry the remainder.
void IntegratedServer::addExperience(float amount) {
    if (amount <= 0.0f || !networkHandler_) return;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        totalExperience_ += static_cast<int>(amount);
        experienceProgress_ += amount /
            static_cast<float>(nextLevelExperience(experienceLevel_));
        while (experienceProgress_ >= 1.0f) {
            experienceProgress_ -= 1.0f;
            ++experienceLevel_;
        }
        while (experienceProgress_ < 0.0f && experienceLevel_ > 0) {
            --experienceLevel_;
            experienceProgress_ += 1.0f;
        }
    }
    // Java MendingEnchantment: each XP point repairs 2 durability on a
    // random mending item — we repair every equipped mending piece by
    // 2*level (deterministic, no RNG needed for the private protocol).
    if (amount > 0.0f) {
        std::lock_guard<std::mutex> invLock(inventoryMutex_);
        auto mend = [&](inventory::ItemStack& stack) {
            if (stack.isEmpty() || stack.damage <= 0) return;
            const int lvl = enchantment::effectiveLevel(stack, enchantment::MENDING);
            if (lvl <= 0) return;
            const int maxD = inventory::itemMaxDamage(stack.item);
            if (maxD <= 0) return;
            stack.damage = std::max(0, stack.damage - 2 * lvl);
        };
        const int sel = playerInventory_.getSelectedSlot();
        if (sel >= 0 && sel < inventory::PlayerInventory::HOTBAR_SIZE)
            mend(playerInventory_.main[sel]);
        for (auto& stack : playerInventory_.armor) mend(stack);
    }
    sendExperienceUpdate();
}



void IntegratedServer::addExperienceLevels(int levels) {
    if (!networkHandler_ || levels == 0) return;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        experienceLevel_ = std::max(0, experienceLevel_ + levels);
    }
    sendExperienceUpdate();
}



void IntegratedServer::sendExperienceUpdate() {
    if (!networkHandler_) return;
    float progress;
    int level;
    int total;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        progress = experienceProgress_;
        level = experienceLevel_;
        total = totalExperience_;
    }
    auto packet = std::make_shared<
        ::network::packet::s2c::play::ExperienceBarUpdateS2CPacket>();
    packet->barProgress = progress;
    packet->experienceLevel = level;
    packet->totalExperience = total;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}



void IntegratedServer::tickUsingItem() {
    int itemId = 0;
    int slotIndex = -1;
    int ticksLeft = 0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (usingItemTicksLeft_ <= 0) return;
        --usingItemTicksLeft_;
        ticksLeft = usingItemTicksLeft_;
        itemId = usingItemId_;
        slotIndex = usingItemSlot_;
    }
    if (ticksLeft > 0) return;

    // Timer elapsed — Java's finishUsing: consume the item and apply
    // its effect (food restores hunger/saturation).
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        usingItemId_ = 0;
        usingItemSlot_ = -1;
        usingItemTicksLeft_ = 0;
    }
    sendEffectsUpdate();

    item::ItemUsageContext context;
    context.world = serverWorld_;
    context.inventory = &playerInventory_;
    context.slot = slotIndex;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        context.playerX = playerX_;
        context.playerY = playerY_;
        context.playerZ = playerZ_;
        context.yaw = playerYaw_;
        context.pitch = playerPitch_;
        context.vitals = &playerVitals_;
        context.invulnerable = playerAbilities_.invulnerable;
        context.creative = networkHandler_ && networkHandler_->gameModeId() == 1;
        context.fallFlying = playerFallFlying_;
    }
    context.notifyBlockChanged = [this](int x, int y, int z, std::uint16_t state) {
        sendBlockUpdate(x, y, z, state, playerDimension_);
    };
    context.applyPotionType = [this](const inventory::ItemStack& stack) {
        std::string msg;
        for (const auto& g : item::potionEffectsForStack(stack))
            applyPlayerEffect(g.id, g.amplifier, g.durationTicks, msg);
        sendEffectsUpdate();
    };
    bool stackChanged = false;
    context.notifyStackChanged = [&stackChanged]() { stackChanged = true; };
    int consumedCount = 1;
    int foodHunger = -1;
    float foodSaturationModifier = 0.0f;

    {
        std::lock_guard<std::mutex> invLock(inventoryMutex_);
        inventory::ItemStack stack = playerInventory_.getSlotByIndex(slotIndex);
        if (stack.item != itemId) return; // switched items mid-use
        item::Item* itemObj = inventory::ItemRegistry::itemForId(itemId);
        if (!itemObj) return;
        consumedCount = stack.count;
        context.stack = &stack;
        itemObj->finishUsing(context);
        playerInventory_.setSlotByIndex(slotIndex, stack);
        if (itemObj->isFood()) {
            if (const auto* fc = itemObj->getFoodComponent()) {
                foodHunger = fc->hunger;
                foodSaturationModifier = fc->saturationModifier;
            }
        }
    }
    // Java LivingEntity.eatFood -> this.hungerManager.add(hunger,
    // saturationModifier): HungerManager owns food state; the vitals
    // mirror syncs immediately so sendVitalsUpdate is accurate.
    if (foodHunger >= 0) {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        hungerManager_.add(foodHunger, foodSaturationModifier);
        syncFoodVitalsLocked();
    }
    // Java Item.finishUsing -> CONSUME_ITEM.trigger(player, stack).
    {
        server::advancement::TriggerContext ctx = advancementContext();
        ctx.itemId = itemId;
        ctx.itemCount = consumedCount;
        fireAdvancements("consume_item", ctx);
    }
    // Java FoodComponent.statusEffect: golden/enchanted golden apple grant
    // Absorption (golden hearts), Regeneration, etc. on finishUsing.
    if (const auto* def = inventory::ItemRegistry::byId(itemId)) {
        for (const auto& fe : item::foodEffectsFor(def->identifier)) {
            std::string msg;
            applyPlayerEffect(fe.id, fe.amplifier, fe.durationTicks, msg);
        }
    }
    sendVitalsUpdate();
    if (stackChanged) sendInventorySync();
}



void IntegratedServer::stopUsingItem() {
    int usedItem = 0;
    int usedSlot = -1;
    int ticksLeft = 0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        usedItem = usingItemId_;
        usedSlot = usingItemSlot_;
        ticksLeft = usingItemTicksLeft_;
        usingItemId_ = 0;
        usingItemSlot_ = -1;
        usingItemTicksLeft_ = 0;
    }
    sendEffectsUpdate();

    // Java TridentItem.onStoppedUsing: releasing a charged trident
    // throws it as a projectile; a riptide-charged trident instead
    // launches the player (no projectile) when in water or rain.
    const auto* tridentDef = inventory::ItemRegistry::byId(usedItem);
    if (tridentDef && tridentDef->identifier == "minecraft:trident" &&
        ticksLeft > 0) {
        constexpr int kTridentMaxUse = 72000;
        const int useTicks = kTridentMaxUse - ticksLeft;
        if (useTicks < 10) return; // Java: i < 10
        int riptide = 0;
        float meleeBonus = 0.0f;
        int loyaltyLvl = 0;
        float tridentGroupBonus[4] = {};
        inventory::ItemStack tridentStack;
        {
            std::lock_guard<std::mutex> lock(inventoryMutex_);
            const inventory::ItemStack held =
                playerInventory_.getSlotByIndex(usedSlot);
            if (held.isEmpty() || held.item != usedItem) return;
            riptide = enchantment::getLevel(held, enchantment::RIPTIDE);
            loyaltyLvl = enchantment::effectiveLevel(
                held, enchantment::LOYALTY);
            // Java TridentEntity.onEntityHit: 8.0 + attack-damage bonus
            // vs the victim's group — sharpness applies to every group,
            // smite/bane/impaling only to theirs (resolved per-hit).
            meleeBonus = enchantment::attackDamageBonus(
                held, enchantment::MobGroup::kDefault);
            tridentGroupBonus[1] = enchantment::effectiveLevel(
                held, enchantment::SMITE) * 2.5f;
            tridentGroupBonus[2] = enchantment::effectiveLevel(
                held, enchantment::BANE_OF_ARTHROPODS) * 2.5f;
            tridentGroupBonus[3] = enchantment::effectiveLevel(
                held, enchantment::IMPALING) * 2.5f;
            tridentStack = held;
        }
        double px = 0.0, py = 0.0, pz = 0.0;
        float yaw = 0.0f, pitch = 0.0f;
        bool creative = false, onGround = false;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            px = playerX_; py = playerY_; pz = playerZ_;
            yaw = playerYaw_; pitch = playerPitch_;
            creative = networkHandler_ && networkHandler_->gameModeId() == 1;
            onGround = playerOnGround_;
        }
        // Java isTouchingWaterOrRain: water at feet/waist, or rain.
        bool waterOrRain = weatherRaining_;
        if (!waterOrRain && serverWorld_) {
            const auto wet = [&](double wy) {
                std::uint16_t id = 0;
                if (!serverWorld_->getBlockIfLoaded(
                        static_cast<int>(std::floor(px)),
                        static_cast<int>(std::floor(wy)),
                        static_cast<int>(std::floor(pz)), id))
                    return false;
                const auto& name = block::Blocks::fromRawId(id).name;
                return name.find("water") != std::string::npos ||
                       name.find("bubble_column") != std::string::npos;
            };
            waterOrRain = wet(py) || wet(py + 0.9);
        }
        if (riptide > 0 && !waterOrRain) return;
        // Java stack.damage(1, player): the trident loses durability
        // (survival only — creative stacks don't degrade, like the bow).
        {
            std::lock_guard<std::mutex> lock(inventoryMutex_);
            auto held = playerInventory_.getSlotByIndex(usedSlot);
            if (!held.isEmpty() && held.item == usedItem && !creative) {
                const int maxD = inventory::itemMaxDamage(held.item);
                if (maxD > 0) {
                    ++held.damage;
                    if (held.damage >= maxD) held = inventory::ItemStack();
                    playerInventory_.setSlotByIndex(usedSlot, held);
                }
            }
        }
        sendInventorySync();

        constexpr double kPi = 3.14159265358979323846;
        const double yawR = static_cast<double>(yaw) * kPi / 180.0;
        const double pitchR = static_cast<double>(pitch) * kPi / 180.0;
        const double dx = -std::sin(yawR) * std::cos(pitchR);
        const double dy = -std::sin(pitchR);
        const double dz = std::cos(yawR) * std::cos(pitchR);

        if (riptide == 0) {
            // TridentEntity: ProjectileEntity.setProperties with speed
            // 2.5 + riptide*0.5 (= 2.5 here) — same gaussian spread as
            // the arrow path.
            static thread_local std::mt19937 rng(std::random_device{}());
            std::normal_distribution<double> gauss(0.0, 0.0075);
            PendingProjectile shot;
            shot.typeId = ::entity::EntityTypes::idForIdentifier(
                "minecraft:trident");
            if (shot.typeId < 0) return;
            shot.x = px; shot.y = py + 1.52; shot.z = pz;
            const double speed = 2.5;
            shot.vx = (dx + gauss(rng)) * speed;
            shot.vy = (dy + gauss(rng)) * speed;
            shot.vz = (dz + gauss(rng)) * speed;
            // TridentEntity.onEntityHit: 8.0 + group attack bonus.
            shot.damage = 8.0f + meleeBonus;
            for (int i = 0; i < 4; ++i)
                shot.groupBonus[i] = tridentGroupBonus[i];
            shot.dimension = playerDimension_;
            // Java TridentEntity owner = the throwing player (id 1) —
            // ArrowEntity grants the owner 5 ticks of hit immunity.
            shot.ownerId = 1;
            // Java: the entity carries the thrown stack and returns it
            // on despawn (loyalty -> inventory, else world drop).
            shot.returnItem = tridentStack;
            shot.hasReturnItem = true;
            shot.loyaltyLevel = loyaltyLvl;
            {
                std::lock_guard<std::mutex> alock(animalsMutex_);
                pendingProjectiles_.push_back(shot);
            }
            // Java lets the TridentEntity carry the stack (pickup /
            // loyalty return); ours despawns on impact, so survival
            // consumes one trident like the thrown item.
            if (!creative) {
                std::lock_guard<std::mutex> lock(inventoryMutex_);
                auto held = playerInventory_.getSlotByIndex(usedSlot);
                if (!held.isEmpty() && held.item == usedItem) {
                    if (held.count > 1) --held.count;
                    else held = inventory::ItemStack();
                    playerInventory_.setSlotByIndex(usedSlot, held);
                    sendInventorySync();
                }
            }
        } else {
            // Java riptide branch: player.addVelocity(lookdir *
            // 3*(1+j)/4); a grounded player also hops up 1.2 blocks.
            const double m = std::sqrt(dx * dx + dy * dy + dz * dz);
            double vx = 0.0, vy = 0.0, vz = 0.0;
            if (m > 0.0) {
                const double n = 3.0 * (1.0 + riptide) / 4.0;
                vx = dx / m * n; vy = dy / m * n; vz = dz / m * n;
            }
            // Java move(SELF, 0, 1.2, 0) is an instant hop — approximate
            // with an upward velocity pop since the client owns motion.
            if (onGround) vy += 0.4;
            if (networkHandler_) {
                auto packet = std::make_shared<
                    ::network::packet::s2c::play::EntityVelocityS2CPacket>();
                packet->entityId = 1; // Java player entity id
                packet->velocityX = vx;
                packet->velocityY = vy;
                packet->velocityZ = vz;
                packet->additive = true;
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                networkHandler_->sendPacket(packet);
            }
            // Java method_6018(20): 20-tick item cooldown.
            setItemCooldown(usedItem, 20);
        }
        return;
    }

    // Java BowItem.onStoppedUsing: releasing the use button fires the
    // arrow — pull progress comes from the held-tick count.
    const auto* bowDef =
        inventory::ItemRegistry::byIdentifier("minecraft:bow");
    if (!bowDef || usedItem != bowDef->id || ticksLeft <= 0) return;
    constexpr int kBowMaxUse = 72000;
    const int useTicks = kBowMaxUse - ticksLeft;
    // Java BowItem.getPullProgress: f = t/20; f = (f*f + 2f)/3, cap 1.
    float power = static_cast<float>(useTicks) / 20.0f;
    power = (power * power + power * 2.0f) / 3.0f;
    if (power > 1.0f) power = 1.0f;
    if (power < 0.1f) return; // Java: too weak, no arrow spent

    double px = 0.0, py = 0.0, pz = 0.0;
    float yaw = 0.0f, pitch = 0.0f;
    bool creative = false;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
        yaw = playerYaw_; pitch = playerPitch_;
        creative = networkHandler_ && networkHandler_->gameModeId() == 1;
    }

    // Java getArrowType: first arrow/spectral/tipped stack in the
    // inventory (main then off-hand); creative needs none.
    int arrowMainSlot = -1;
    bool arrowInOffHand = false;
    int ammoItemId = 0;
    std::string ammoPotionType;
    // Java BowItem.onStoppedUsing enchant reads: INFINITY (arrow
    // conservation), POWER (damage), PUNCH (knockback), FLAME (ignite).
    int infinityLvl = 0, powerLvl = 0, punchLvl = 0, flameLvl = 0;
    {
        std::lock_guard<std::mutex> ilock(inventoryMutex_);
        const inventory::ItemStack bowStack =
            playerInventory_.getSlotByIndex(usedSlot);
        if (!bowStack.isEmpty() && bowStack.item == usedItem) {
            infinityLvl = enchantment::effectiveLevel(
                bowStack, enchantment::INFINITY_ENCHANT);
            powerLvl = enchantment::effectiveLevel(
                bowStack, enchantment::POWER);
            punchLvl = enchantment::effectiveLevel(
                bowStack, enchantment::PUNCH);
            flameLvl = enchantment::effectiveLevel(
                bowStack, enchantment::FLAME);
        }
        auto isAmmo = [](int item) {
            const auto* def = inventory::ItemRegistry::byId(item);
            return def && (def->identifier == "minecraft:arrow" ||
                def->identifier == "minecraft:spectral_arrow" ||
                def->identifier == "minecraft:tipped_arrow");
        };
        for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE; ++i) {
            const auto& s = playerInventory_.main[i];
            if (!s.isEmpty() && isAmmo(s.item)) {
                arrowMainSlot = i;
                ammoItemId = s.item;
                ammoPotionType = s.potionType;
                break;
            }
        }
        if (arrowMainSlot < 0) {
            const auto& s =
                playerInventory_.offHand[inventory::PlayerInventory::OFFHAND_SIZE - 1];
            if (!s.isEmpty() && isAmmo(s.item)) {
                arrowInOffHand = true;
                ammoItemId = s.item;
                ammoPotionType = s.potionType;
            }
        }
        // Java: bl2 = (creative || infinity>0) && ammo == arrow — the
        // arrow is not consumed; spectral/tipped arrows still are.
        bool infiniteArrow = false;
        if (infinityLvl > 0 && ammoItemId > 0) {
            const auto* ammoDef = inventory::ItemRegistry::byId(ammoItemId);
            infiniteArrow = ammoDef &&
                ammoDef->identifier == "minecraft:arrow";
        }
        if (!creative && !infiniteArrow &&
            (arrowMainSlot >= 0 || arrowInOffHand)) {
            if (arrowMainSlot >= 0) {
                auto& s = playerInventory_.main[arrowMainSlot];
                if (s.count > 1) --s.count; else s = inventory::ItemStack();
            } else {
                auto& s = playerInventory_
                    .offHand[inventory::PlayerInventory::OFFHAND_SIZE - 1];
                if (s.count > 1) --s.count; else s = inventory::ItemStack();
            }
        }
        // Java stack.damage(1): the bow takes 1 durability per shot
        // (survival only — creative stacks don't degrade).
        if (!creative && usedSlot >= 0) {
            inventory::ItemStack held =
                playerInventory_.getSlotByIndex(usedSlot);
            if (!held.isEmpty() && held.item == bowDef->id) {
                const int maxD = inventory::itemMaxDamage(held.item);
                if (maxD > 0) {
                    ++held.damage;
                    if (held.damage >= maxD) held = inventory::ItemStack();
                    playerInventory_.setSlotByIndex(usedSlot, held);
                }
            }
        }
    }
    sendInventorySync();

    // Java ArrowItem.createArrow + setProperties(shooter, pitch, yaw,
    // 0, power*3, 1.0): launch direction * speed + gaussian spread.
    constexpr double kPi = 3.14159265358979323846;
    const double yawR = static_cast<double>(yaw) * kPi / 180.0;
    const double pitchR = static_cast<double>(pitch) * kPi / 180.0;
    double dx = -std::sin(yawR) * std::cos(pitchR);
    double dy = -std::sin(pitchR);
    double dz = std::cos(yawR) * std::cos(pitchR);
    const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (len <= 0.0) return;
    dx /= len; dy /= len; dz /= len;
    static thread_local std::mt19937 rng(std::random_device{}());
    std::normal_distribution<double> gauss(0.0, 0.0075);
    const double speed = static_cast<double>(power) * 3.0;
    const double vx = (dx + gauss(rng)) * speed;
    const double vy = (dy + gauss(rng)) * speed;
    const double vz = (dz + gauss(rng)) * speed;

    PendingProjectile shot;
    shot.typeId = ::entity::EntityTypes::idForIdentifier("minecraft:arrow");
    if (shot.typeId < 0) return;
    shot.x = px; shot.y = py + 1.52; shot.z = pz;
    shot.vx = vx; shot.vy = vy; shot.vz = vz;
    // Java arrow damage 2.0; a fully-drawn shot is critical (~1.5x).
    shot.damage = power >= 1.0f ? 3.0f : 2.0f;
    // Java BowItem.onStoppedUsing: POWER adds j*0.5+0.5 damage, PUNCH
    // sets knockback level, FLAME ignites the arrow for 100 ticks
    // (victims catch fire 5s on hit).
    if (powerLvl > 0) shot.damage += powerLvl * 0.5f + 0.5f;
    shot.punch = punchLvl;
    if (flameLvl > 0) shot.igniteTicks = 100;
    // Java SpectralArrowItem/TippedArrowItem: spectral arrows inflict
    // Glowing for 10s; tipped arrows carry their potion's first effect.
    {
        const auto* ammoDef = inventory::ItemRegistry::byId(ammoItemId);
        if (ammoDef) {
            if (ammoDef->identifier == "minecraft:spectral_arrow") {
                shot.effectId = static_cast<int>(effect::Id::GLOWING);
                shot.effectAmplifier = 0;
                shot.effectDurationTicks = 200;
            } else if (ammoDef->identifier == "minecraft:tipped_arrow" &&
                       !ammoPotionType.empty()) {
                const auto& grants = item::potionEffectsFor(ammoPotionType);
                if (!grants.empty()) {
                    shot.effectId = static_cast<int>(grants.front().id);
                    shot.effectAmplifier = grants.front().amplifier;
                    shot.effectDurationTicks = grants.front().durationTicks;
                }
            }
        }
    }
    shot.dimension = playerDimension_;
    // Java ArrowEntity owner = the shooting player (id 1) — grants the
    // owner 5 ticks of hit immunity and kill credit.
    shot.ownerId = 1;
    {
        std::lock_guard<std::mutex> alock(animalsMutex_);
        pendingProjectiles_.push_back(shot);
    }
}



void IntegratedServer::killPlayer() {
    // Java: entity.kill() -> health 0 -> dead. The client shows the death
    // screen and sends PERFORM_RESPAWN when the player clicks Respawn.
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerVitals_.health = 0.0f;
        fallDistance_ = 0.0;
    }
    sendVitalsUpdate();
}



void IntegratedServer::trySleepBed(int x, int y, int z) {
    // Java ServerPlayerEntity.trySleep: the bed becomes the respawn
    // point and the player wakes on top of it.
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        saveSpawnX_ = x;
        saveSpawnY_ = y + 1;
        saveSpawnZ_ = z;
    }
    // Java ServerWorld.isNight: timeOfDay % 24000 > 12542.
    const std::int64_t tod = overworldTimeOfDay_ % 24000;
    if (tod <= 12542) {
        if (networkHandler_) {
            networkHandler_->sendChatMessage(
                "You can sleep only at night or during thunderstorms");
        }
        return;
    }
    // Java wakeUp: the clock jumps to the next 06:00 (timeOfDay 0) and
    // TIME_SINCE_REST resets — phantoms stop stalking a well-rested
    // player (PhantomSpawner's insomnia check).
    overworldTimeOfDay_ = 0;
    timeSinceRestTicks_ = 0;
    // Java ServerPlayerEntity.trySleep -> SLEPT_IN_BED.trigger.
    fireAdvancements("slept_in_bed", advancementContext());
}



float IntegratedServer::reduceDamageByArmor(float damage,
                                            PlayerDamageKind kind) {
    // Java LivingEntity.applyArmorToDamage / getDamageAgainst.
    int armorPoints = 0;
    float armorToughness = 0.0f;
    {
        std::lock_guard<std::mutex> invLock(inventoryMutex_);
        for (const inventory::ItemStack& stack : playerInventory_.armor) {
            if (stack.isEmpty()) continue;
            if (const item::Item* itemObj =
                    inventory::ItemRegistry::itemForId(stack.item)) {
                armorPoints += itemObj->getArmorPoints();
                armorToughness += itemObj->getArmorToughness();
            }
        }
    }
    // Java DamageSources.FELL bypassesArmor: falls take no armor or
    // toughness reduction (enchantment EPF below still applies —
    // feather falling is the fall-specific protection).
    float result = damage;
    if (kind != PlayerDamageKind::kFall) {
        const float armor = std::min(20.0f, static_cast<float>(armorPoints));
        const float reduction = std::min(
            20.0f, std::max(armor / 5.0f,
                            armor - damage / (2.0f + armorToughness / 4.0f)));
        result = damage * (1.0f - reduction / 25.0f);
    }
    // Java EnchantmentHelper.getProtectionAmount: PROTECTION counts its
    // level against every source; the typed variants only count against
    // their DamageSource (fire x2, fall x3 via feather falling, explosion
    // x2, projectile x2). EPF caps at 20 -> extra epf/25 reduction.
    int epf = 0;
    for (const inventory::ItemStack& stack : playerInventory_.armor) {
        if (stack.isEmpty()) continue;
        epf += enchantment::effectiveLevel(stack, enchantment::PROTECTION);
        switch (kind) {
        case PlayerDamageKind::kFall:
            epf += 3 * enchantment::effectiveLevel(stack, enchantment::FEATHER_FALLING);
            break;
        case PlayerDamageKind::kFire:
            epf += 2 * enchantment::effectiveLevel(stack, enchantment::FIRE_PROTECTION);
            break;
        case PlayerDamageKind::kExplosion:
            epf += 2 * enchantment::effectiveLevel(stack, enchantment::BLAST_PROTECTION);
            break;
        case PlayerDamageKind::kProjectile:
            epf += 2 * enchantment::effectiveLevel(stack, enchantment::PROJECTILE_PROTECTION);
            break;
        case PlayerDamageKind::kGeneric:
            break;
        }
    }
    epf = std::min(20, epf);
    if (epf > 0) result *= 1.0f - epf / 25.0f;
    return result;
}



void IntegratedServer::wearArmor(float amount) {
    // Java PlayerInventory.damageArmor: armor = amount/4 (min 1) wear per
    // piece; ItemStack.damage(amount, random, player) applies per-point
    // UNBREAKING prevention with the armor-specific rule.
    if (amount <= 0.0f) return;
    float wear = amount / 4.0f;
    if (wear < 1.0f) wear = 1.0f;
    const int points = static_cast<int>(wear);
    bool changed = false;
    // Java ItemStack.damage -> ITEM_DURABILITY_CHANGED.trigger per piece.
    std::vector<std::pair<int, int>> durabilityHits;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        static thread_local std::mt19937 rng(std::random_device{}());
        for (int i = 0; i < inventory::PlayerInventory::ARMOR_SIZE; ++i) {
            inventory::ItemStack& stack = playerInventory_.armor[i];
            if (stack.isEmpty()) continue;
            const int maxD = inventory::itemMaxDamage(stack.item);
            if (maxD <= 0) continue;
            const int unb = enchantment::combatEnchantLevel(
                stack, enchantment::UNBREAKING);
            int applied = 0;
            for (int k = 0; k < points; ++k) {
                bool prevent = false;
                if (unb > 0) {
                    // Java UnbreakingEnchantment.shouldPreventDamage:
                    // armor bypasses the level roll 60% of the time;
                    // otherwise nextInt(level+1) > 0 prevents.
                    if (std::uniform_real_distribution<float>(0.0f, 1.0f)(rng) >= 0.6f)
                        prevent = std::uniform_int_distribution<int>(0, unb)(rng) > 0;
                }
                if (!prevent) ++applied;
            }
            if (applied <= 0) continue;
            stack.damage += applied;
            changed = true;
            durabilityHits.emplace_back(stack.item, maxD - stack.damage);
            // Java ItemStack.damage -> break: stack empties, damage resets.
            if (stack.damage >= maxD) stack = inventory::ItemStack{};
        }
    }
    if (changed) sendInventorySyncLocked();
    for (const auto& [itemId, remaining] : durabilityHits) {
        server::advancement::TriggerContext dctx = advancementContextLocked();
        dctx.itemId = itemId;
        dctx.durabilityRemaining = remaining;
        fireAdvancements("item_durability_changed", dctx);
    }
}



// Java LivingEntity.applyDamage ordering for the player: armor ->
// enchantments (RESISTANCE lives in applyEnchantmentsToDamage) ->
// absorption -> health. Call with playerStateMutex_ held.
float IntegratedServer::damagePlayerLocked(float amount, bool useArmor,
                                           bool useResistance,
                                           PlayerDamageKind kind,
                                           bool outOfWorld, float exhaustion) {
    // Java LivingEntity.damage early-outs: creative/spectator players are
    // invulnerable, dead entities take no damage.
    if (saveGameMode_ == "creative" || saveGameMode_ == "spectator")
        return 0.0f;
    if (amount <= 0.0f || playerVitals_.health <= 0.0f) return 0.0f;
    // Java LivingEntity.damage hurt-resistant window: while
    // timeUntilRegen > 10 (the first half of the 20-tick cooldown) only
    // damage exceeding the last raw hit applies; follow-up hits do NOT
    // reset the timer. Otherwise the timer restarts at 20 and the full
    // amount goes through applyDamage.
    if (hurtResistantTime_ > 10) {
        if (amount <= lastDamage_) return 0.0f;
        const float excess = amount - lastDamage_;
        lastDamage_ = amount;
        return applyDamageLocked(excess, useArmor, useResistance, kind,
                                 outOfWorld, exhaustion);
    }
    lastDamage_ = amount;
    hurtResistantTime_ = 20;
    return applyDamageLocked(amount, useArmor, useResistance, kind,
                             outOfWorld, exhaustion);
}



float IntegratedServer::applyDamageLocked(float amount, bool useArmor,
                                          bool useResistance,
                                          PlayerDamageKind kind,
                                          bool outOfWorld, float exhaustion) {
    // Java LivingEntity.applyDamage: armor -> enchantments (RESISTANCE
    // lives in applyEnchantmentsToDamage) -> absorption -> health. Armor
    // reduction only applies when the source doesn't bypass it (falls
    // do — DamageSources.FELL bypassesArmor). Call with playerStateMutex_
    // held; `amount` is the post-i-frame-gate raw damage.
    const bool armorApplies = useArmor && kind != PlayerDamageKind::kFall;
    if (armorApplies) wearArmor(amount);
    if (useArmor) amount = reduceDamageByArmor(amount, kind);
    if (useResistance) {
        // Java: amount *= max((25 - (amp+1)*5) / 25, 0).
        const int amp = effect::amplifier(playerEffects_, effect::Id::RESISTANCE);
        if (amp >= 0) {
            const float factor = std::max(
                0.0f, 1.0f - 0.2f * static_cast<float>(amp + 1));
            amount *= factor;
        }
    }
    // Java: absorption hearts soak damage before health.
    const float absorbed = std::min(absorptionAmount_, amount);
    absorptionAmount_ -= absorbed;
    const float healthDamage = amount - absorbed;
    if (healthDamage <= 0.0f) return 0.0f;
    // Java PlayerEntity.applyDamage: addExhaustion(source.getExhaustion())
    // after the absorption soak, before health drops — and only when the
    // hit actually damages health. PlayerEntity.addExhaustion ignores
    // invulnerable players.
    if (!playerAbilities_.invulnerable) hungerManager_.addExhaustion(exhaustion);
    playerVitals_.health = std::max(
        0.0f, playerVitals_.health - healthDamage);
    // Java LivingEntity.method_6095: health <= 0 after damage tries the
    // totem of undying before onDeath runs (void damage bypasses it).
    if (playerVitals_.health <= 0.0f && !outOfWorld)
        tryUseTotemOfUndying();
    return healthDamage;
}



void IntegratedServer::syncFoodVitalsLocked() {
    // playerVitals_ is the HealthUpdateS2CPacket/persistence mirror of
    // HungerManager state — call after any hungerManager_ mutation.
    playerVitals_.foodLevel = hungerManager_.getFoodLevel();
    playerVitals_.saturation = hungerManager_.getSaturationLevel();
}

void IntegratedServer::addPlayerExhaustion(float exhaustion) {
    // Java PlayerEntity.addExhaustion: invulnerable players accumulate
    // nothing; HungerManager.addExhaustion caps at 40. Safe to call
    // without playerStateMutex_ held (attack path runs unlocked).
    std::lock_guard<std::mutex> lock(playerStateMutex_);
    if (playerAbilities_.invulnerable) return;
    hungerManager_.addExhaustion(exhaustion);
}

void IntegratedServer::applyGameModeAbilities(int gameModeId) {
    // Java GameMode.setAbilities: creative grants allowFlying+
    // creativeMode+invulnerable; spectator grants allowFlying+
    // invulnerable+flying (creativeMode cleared); survival/adventure
    // clear every flag including flying. allowModifyWorld is false for
    // adventure and spectator (isBlockBreakingRestricted).
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        const bool creative = gameModeId == 1;
        const bool spectator = gameModeId == 3;
        playerAbilities_.allowFlying = creative || spectator;
        playerAbilities_.creativeMode = creative;
        playerAbilities_.invulnerable = creative || spectator;
        playerAbilities_.flying = spectator;
        playerAbilities_.allowModifyWorld =
            gameModeId != 2 && gameModeId != 3;
    }
    sendAbilitiesUpdate();
}

void IntegratedServer::sendAbilitiesUpdate() {
    // Java ServerPlayerEntity.sendAbilitiesUpdate ->
    // PlayerAbilitiesS2CPacket(abilities). Java also calls
    // updatePotionVisibility(); we have no potion-visibility system.
    if (!networkHandler_) return;
    entity::player::PlayerAbilities abilities;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        abilities = playerAbilities_;
    }
    auto packet = std::make_shared<
        ::network::packet::s2c::play::PlayerAbilitiesS2CPacket>();
    packet->invulnerable = abilities.invulnerable;
    packet->flying = abilities.flying;
    packet->allowFlying = abilities.allowFlying;
    packet->creativeMode = abilities.creativeMode;
    packet->flySpeed = abilities.getFlySpeed();
    packet->walkSpeed = abilities.getWalkSpeed();
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}

void IntegratedServer::onUpdatePlayerAbilities(bool flying) {
    // Java ServerPlayNetworkHandler.onPlayerAbilities:
    // abilities.flying = packet.isFlying() && abilities.allowFlying.
    std::lock_guard<std::mutex> lock(playerStateMutex_);
    playerAbilities_.flying = flying && playerAbilities_.allowFlying;
}

bool IntegratedServer::tryUseTotemOfUndying() {
    // Java scans Hand.values() (MAIN_HAND then OFF_HAND) for the first
    // totem stack and decrements it.
    static const int totemId = [] {
        const auto* def = inventory::ItemRegistry::byIdentifier(
            "minecraft:totem_of_undying");
        return def ? def->id : -1;
    }();
    if (totemId < 0) return false;

    inventory::ItemStack usedStack;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        inventory::ItemStack& main =
            playerInventory_.main[playerInventory_.getSelectedSlot()];
        inventory::ItemStack& off = playerInventory_.offHand[0];
        inventory::ItemStack* hand = nullptr;
        if (!main.isEmpty() && main.item == totemId) hand = &main;
        else if (!off.isEmpty() && off.item == totemId) hand = &off;
        if (!hand) return false;
        usedStack = *hand;
        --hand->count;
        if (hand->count <= 0) *hand = inventory::ItemStack{};
    }
    sendInventorySyncLocked();

    // Java method_6095: setHealth(1.0), clearStatusEffects, then
    // Regeneration II (900t) + Absorption II (100t).
    playerVitals_.health = 1.0f;
    effect::clear(playerEffects_);
    // Attribute contributions of the cleared effects are reconciled the
    // same way tickStatusEffects does each tick.
    absorptionBonus_ = 0.0f;
    absorptionAmount_ = 0.0f;
    const int hbAmp =
        effect::amplifier(playerEffects_, effect::Id::HEALTH_BOOST);
    const float desiredMaxBonus =
        hbAmp >= 0 ? 4.0f * static_cast<float>(hbAmp + 1) : 0.0f;
    playerVitals_.maxHealth += desiredMaxBonus - maxHealthBonus_;
    maxHealthBonus_ = desiredMaxBonus;
    playerVitals_.health =
        std::min(playerVitals_.health, playerVitals_.maxHealth);
    effect::apply(playerEffects_, effect::Id::REGENERATION, 1, 900);
    effect::apply(playerEffects_, effect::Id::ABSORPTION, 1, 100);
    // Absorption II grants its 8 bonus hearts immediately (Java's
    // attribute modifier applies on addStatusEffect, not next tick).
    const int absAmp =
        effect::amplifier(playerEffects_, effect::Id::ABSORPTION);
    const float desiredAbs =
        absAmp >= 0 ? 4.0f * static_cast<float>(absAmp + 1) : 0.0f;
    absorptionAmount_ = std::max(
        0.0f, absorptionAmount_ + (desiredAbs - absorptionBonus_));
    absorptionBonus_ = desiredAbs;
    effectsDirty_ = true;

    // Java: Stats.USED(TOTEM_OF_UNDYING) + Criterions.USED_TOTEM with
    // the consumed stack (pre-decrement copy).
    {
        server::advancement::TriggerContext ctx = advancementContextLocked();
        ctx.itemId = usedStack.item;
        ctx.itemCount = usedStack.count;
        fireAdvancements("used_totem", ctx);
    }

    // Java world.sendEntityStatus(this, 35) — the client turns it into
    // the totem particle burst. Entity id 1 is the local ClientPlayerEntity.
    if (networkHandler_) {
        auto packet =
            std::make_shared<::network::packet::s2c::play::EntityStatusS2CPacket>();
        packet->entityId = 1;
        packet->status = 35;
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(packet);
    }
    return true;
}

bool IntegratedServer::isBlockingPlayerHitLocked(double attackerX,
                                                 double attackerZ) {
    // Java LivingEntity.method_6061: only a held BLOCK-use item counts.
    if (usingItemId_ <= 0 || usingItemTicksLeft_ <= 0) return false;
    const item::Item* held =
        inventory::ItemRegistry::itemForId(usingItemId_);
    if (!held || held->getUseAction() != util::UseAction::BLOCK)
        return false;
    // Java method_6039: the use must have run >= 5 ticks (block delay).
    if (held->getMaxUseTime() - usingItemTicksLeft_ < 5) return false;
    const double toX = attackerX - playerX_;
    const double toZ = attackerZ - playerZ_;
    const double len = std::sqrt(toX * toX + toZ * toZ);
    if (len < 1.0e-4) return true; // point-blank: treat as frontal
    // Player look vector on XZ uses (-sin(yaw), cos(yaw)); a frontal hit
    // means the attacker sits in the direction the player faces.
    const double yawRad = static_cast<double>(playerYaw_) * M_PI / 180.0;
    const double dot =
        (toX / len) * (-std::sin(yawRad)) +
        (toZ / len) * std::cos(yawRad);
    return dot > 0.0;
}

void IntegratedServer::damageBlockingShieldLocked(float amount) {
    // Java PlayerEntity.damageShield: only hits >= 3 damage wear it.
    if (amount < 3.0f) return;
    static const int shieldId = [] {
        const auto* def =
            inventory::ItemRegistry::byIdentifier("minecraft:shield");
        return def ? def->id : -1;
    }();
    if (shieldId < 0 || usingItemId_ != shieldId) return;
    if (networkHandler_ && networkHandler_->gameModeId() == 1) return;
    const int durabilityLoss = 1 + static_cast<int>(std::floor(amount));
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        auto held = playerInventory_.getSlotByIndex(usingItemSlot_);
        if (held.isEmpty() || held.item != shieldId) return;
        const int maxD = inventory::itemMaxDamage(held.item);
        if (maxD <= 0) return;
        held.damage += durabilityLoss;
        if (held.damage >= maxD) held = inventory::ItemStack{};
        playerInventory_.setSlotByIndex(usingItemSlot_, held);
    }
    sendInventorySyncLocked();
}

void IntegratedServer::tickStatusEffects() {
    bool changed = false;
    bool absorptionChanged = false;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        // Java ServerPlayerEntity.tick: timeUntilRegen counts down once
        // per tick (LivingEntity.onLivingUpdate skips the decrement for
        // players — it happens here instead). Runs for every gamemode.
        if (hurtResistantTime_ > 0) --hurtResistantTime_;
        // Java: dead entities don't tick status effects.
        if (playerVitals_.health <= 0.0f) return;
        // Java LivingEntity.initAi + field_6239: flag 7 survives only
        // while airborne (!onGround, no vehicle) with a usable elytra in
        // the chest slot; every 20th glide tick damages it by 1
        // (UNBREAKING applies via the generic non-armor roll).
        {
            const bool wasGliding = playerFallFlying_;
            if (wasGliding) ++fallFlyingTicks_;
            else fallFlyingTicks_ = 0;
            bool ff = wasGliding && !playerOnGround_;
            if (ff) {
                inventory::ItemStack chest;
                {
                    std::lock_guard<std::mutex> ilock(inventoryMutex_);
                    chest = playerInventory_.armor[1];
                }
                const auto* elytraDef =
                    inventory::ItemRegistry::byIdentifier("minecraft:elytra");
                const int maxD = inventory::itemMaxDamage(chest.item);
                const bool usable = elytraDef && !chest.isEmpty() &&
                    chest.item == elytraDef->id && maxD > 0 &&
                    chest.damage < maxD - 1;
                if (!usable) {
                    ff = false;
                } else if (fallFlyingTicks_ % 20 == 19) {
                    const int unb = enchantment::combatEnchantLevel(
                        chest, enchantment::UNBREAKING);
                    static thread_local std::mt19937 rng(
                        std::random_device{}());
                    bool prevent = unb > 0 &&
                        std::uniform_int_distribution<int>(0, unb)(rng) > 0;
                    if (!prevent) {
                        bool broke = false;
                        int remaining = 0;
                        {
                            std::lock_guard<std::mutex> ilock(inventoryMutex_);
                            inventory::ItemStack& worn =
                                playerInventory_.armor[1];
                            if (!worn.isEmpty() &&
                                inventory::itemMaxDamage(worn.item) == maxD) {
                                worn.damage += 1;
                                if (worn.damage >= maxD) {
                                    worn = inventory::ItemStack{};
                                    broke = true;
                                } else {
                                    remaining = maxD - worn.damage;
                                }
                            }
                        }
                        if (broke || remaining > 0) {
                            sendInventorySyncLocked();
                            if (remaining > 0) {
                                server::advancement::TriggerContext dctx =
                                    advancementContextLocked();
                                dctx.itemId = chest.item;
                                dctx.durabilityRemaining = remaining;
                                fireAdvancements("item_durability_changed",
                                                 dctx);
                            }
                        }
                        // Re-validate: a broken elytra ends the glide.
                        if (broke) ff = false;
                    }
                }
            } else {
                fallFlyingTicks_ = 0;
            }
            playerFallFlying_ = ff;
        }
        const float prevAbsorption = absorptionAmount_;
        changed = effect::tick(playerEffects_);

        // Java AbsorptionStatusEffect / HealthBoostStatusEffect attribute
        // contributions: apply adds 4*(amp+1) hearts / +4 max health per
        // level; expiry subtracts exactly the granted bonus.
        const int absAmp =
            effect::amplifier(playerEffects_, effect::Id::ABSORPTION);
        const float desiredAbs =
            absAmp >= 0 ? 4.0f * static_cast<float>(absAmp + 1) : 0.0f;
        absorptionAmount_ = std::max(
            0.0f, absorptionAmount_ + (desiredAbs - absorptionBonus_));
        absorptionBonus_ = desiredAbs;
        const int hbAmp =
            effect::amplifier(playerEffects_, effect::Id::HEALTH_BOOST);
        const float desiredMaxBonus =
            hbAmp >= 0 ? 4.0f * static_cast<float>(hbAmp + 1) : 0.0f;
        playerVitals_.maxHealth += desiredMaxBonus - maxHealthBonus_;
        maxHealthBonus_ = desiredMaxBonus;
        playerVitals_.health =
            std::min(playerVitals_.health, playerVitals_.maxHealth);

        // Java StatusEffect.canApplyUpdateEffect tick rates.
        if (const auto* e =
                effect::find(playerEffects_, effect::Id::REGENERATION)) {
            // Heal 1 every 50>>amp ticks while below max health.
            int interval = 50 >> e->amplifier;
            if (interval <= 0) interval = 1;
            if (e->durationTicks % interval == 0 &&
                playerVitals_.health < playerVitals_.maxHealth) {
                playerVitals_.health = std::min(
                    playerVitals_.maxHealth, playerVitals_.health + 1.0f);
            }
        }
        const bool invulnerable =
            saveGameMode_ == "creative" || saveGameMode_ == "spectator";
        if (!invulnerable) {
            if (const auto* e =
                    effect::find(playerEffects_, effect::Id::POISON)) {
                // Poison: 1 magic damage every 25>>amp ticks, never below
                // 1 HP (Java entity.heal floor).
                int interval = 25 >> e->amplifier;
                if (interval <= 0) interval = 1;
                if (e->durationTicks % interval == 0 &&
                    playerVitals_.health > 1.0f) {
                    damagePlayerLocked(1.0f, false, true);
                }
            }
            if (const auto* e =
                    effect::find(playerEffects_, effect::Id::WITHER)) {
                // Wither: 1 damage every 40>>amp ticks (can kill).
                int interval = 40 >> e->amplifier;
                if (interval <= 0) interval = 1;
                if (e->durationTicks % interval == 0) {
                    damagePlayerLocked(1.0f, false, true);
                }
            }
        }
        if (const auto* e =
                effect::find(playerEffects_, effect::Id::HUNGER)) {
            // Java StatusEffect.applyUpdateEffect HUNGER:
            // addExhaustion(0.005 * (amp+1)) — invulnerable players
            // (creative/spectator) accumulate nothing.
            if (!playerAbilities_.invulnerable) {
                hungerManager_.addExhaustion(
                    0.005f * static_cast<float>(e->amplifier + 1));
            }
        }
        absorptionChanged = absorptionAmount_ != prevAbsorption;
    }
    // Java LivingEntity.onStatusEffectsChanged -> EFFECTS_CHANGED.trigger
    // (fires on expiry/removal here; apply/clear paths fire their own).
    if (changed) fireAdvancements("effects_changed", advancementContext());
    if (changed) effectsDirty_ = true;
    // Absorption can change without any effect-list change (damage soaked
    // by hearts, bonus expiry) — the packet carries it, so resend on drift.
    if (effectsDirty_ || absorptionChanged) {
        effectsDirty_ = false;
        sendEffectsUpdate();
    }
}



void IntegratedServer::sendEffectsUpdate() {
    if (!networkHandler_) return;
    auto packet =
        std::make_shared<::network::packet::s2c::play::StatusEffectsS2CPacket>();
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        packet->effects.reserve(playerEffects_.size());
        for (const auto& e : playerEffects_) {
            if (!effect::showsIcon(static_cast<effect::Id>(e.id))) continue;
            packet->effects.push_back(
                {static_cast<std::uint8_t>(e.id),
                 static_cast<std::uint8_t>(std::clamp(e.amplifier, 0, 255)),
                 e.durationTicks, e.maxDurationTicks});
        }
        packet->absorptionHearts = absorptionAmount_;
        packet->fireTicks = playerFireTicks_;
        packet->useHand = usingItemTicksLeft_ > 0
            ? (usingItemSlot_ == inventory::PlayerInventory::OFFHAND_INDEX ? 1 : 0)
            : -1;
        packet->useTicksLeft = usingItemTicksLeft_;
    }
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(packet);
    }
    // ::util::Logger::info("Fx", "sendEffectsUpdate: " +
    //     std::to_string(packet->effects.size()) + " effects");
}



effect::EffectList IntegratedServer::playerEffectsSnapshot() {
    std::lock_guard<std::mutex> lock(playerStateMutex_);
    return playerEffects_;
}



bool IntegratedServer::applyPlayerEffect(effect::Id id, int amplifier,
                                         int durationTicks,
                                         std::string& outMessage) {
    amplifier = std::clamp(amplifier, 0, 255);
    durationTicks = std::max(-1, durationTicks);
    bool appliedEffect = false;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (effect::isInstant(id)) {
            // Java InstantStatusEffect.applyUpdateEffect: instant_health
            // heals max(4<<amp, 0); instant_damage deals 6<<amp; saturation
            // restores food. Players are never undead.
            const int shift = amplifier > 8 ? 8 : amplifier;
            switch (id) {
            case effect::Id::INSTANT_HEALTH:
                playerVitals_.health = std::min(
                    playerVitals_.maxHealth,
                    playerVitals_.health +
                        static_cast<float>(4 << shift));
                break;
            case effect::Id::INSTANT_DAMAGE:
                damagePlayerLocked(
                    static_cast<float>(6 << shift), false, true);
                break;
            case effect::Id::SATURATION:
                // Java StatusEffect.applyUpdateEffect SATURATION:
                // hungerManager.add(amplifier + 1, 1.0f).
                hungerManager_.add(amplifier + 1, 1.0f);
                break;
            default:
                break;
            }
        } else if (!effect::apply(playerEffects_, id, amplifier,
                                  durationTicks)) {
            outMessage = "Could not apply effect";
            return false;
        } else {
            effectsDirty_ = true;
            appliedEffect = true;
        }
    }
    // Java LivingEntity.addStatusEffect -> EFFECTS_CHANGED.trigger.
    if (appliedEffect)
        fireAdvancements("effects_changed", advancementContext());
    if (effectsDirty_) {
        effectsDirty_ = false;
        sendEffectsUpdate();
    }
    syncVitalsIfChanged();
    const std::string level =
        amplifier > 0 ? " " + std::to_string(amplifier + 1) : "";
    outMessage = "Applied " + std::string(effect::name(id)) + level;
    return true;
}



bool IntegratedServer::clearPlayerEffect(effect::Id id) {
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (!effect::clear(playerEffects_, id)) return false;
        effectsDirty_ = true;
    }
    effectsDirty_ = false;
    // Java LivingEntity.removeStatusEffect -> EFFECTS_CHANGED.trigger.
    fireAdvancements("effects_changed", advancementContext());
    sendEffectsUpdate();
    return true;
}



void IntegratedServer::tickPlayerVitals() {
    if (!serverWorld_) return;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (playerVitals_.health <= 0.0f) return; // Java: dead entities don't tick vitals
    }

    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        py = playerY_;
        pz = playerZ_;
    }
    // Java PlayerEntity.getActiveEyeHeight: FALL_FLYING drops the eye to
    // 0.4 (prone); standing is 1.62.
    double kEyeHeight = 1.62;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (playerFallFlying_) kEyeHeight = 0.4;
    }
    constexpr double kWidth = 0.6;

    // Java Entity.isInsideWall: 8 samples around the eye; suffocate when a
    // solid non-fluid block occupies any of them.
    bool insideWall = false;
    for (int i = 0; i < 8 && !insideWall; ++i) {
        const int j = static_cast<int>(std::floor(
            py + static_cast<double>((i & 1) - 0.5) * 0.1 + kEyeHeight));
        const int k = static_cast<int>(std::floor(
            px + static_cast<double>(((i >> 1) & 1) - 0.5) * kWidth * 0.8));
        const int l = static_cast<int>(std::floor(
            pz + static_cast<double>(((i >> 2) & 1) - 0.5) * kWidth * 0.8));
        const std::uint16_t id = serverWorld_->getBlock(k, j, l);
        const block::BlockDefinition& def = block::Blocks::fromRawId(id);
        if (def.solid && !def.fluid) insideWall = true;
    }

    // Java Entity.isSubmergedIn(WATER): the eye block is water and the eye
    // sits below the fluid surface height (+0.111 epsilon).
    bool submerged = false;
    {
        const double eyeY = py + kEyeHeight;
        const int ex = static_cast<int>(std::floor(px));
        const int ey = static_cast<int>(std::floor(eyeY));
        const int ez = static_cast<int>(std::floor(pz));
        const std::uint16_t id = serverWorld_->getBlock(ex, ey, ez);
        const block::BlockDefinition& def = block::Blocks::fromRawId(id);
        if (def.fluid && def.name.find("water") != std::string::npos) {
            float height = 1.0f;
            const std::string key = block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(id));
            if (key.find("falling=true") != std::string::npos) {
                height = 1.0f;
            } else if (const auto p = key.find("level="); p != std::string::npos) {
                // Java FluidBlock.LEVEL blockstate: 0=still (renders as
                // getLevel()=8), 1-15=flowing/falling.
                const int raw = std::atoi(key.c_str() + p + 6);
                height = std::min(1.0f,
                    (raw == 0 ? 8 : std::min(raw, 9)) / 9.0f);
            }
            submerged = eyeY < static_cast<double>(ey) + height + 0.111;
        }
    }

    // Java FireBlock/LavaBlock entityInside: standing inside fire or lava
    // deals damage (1.0 fire, 4.0 lava per half-second, approximated per 10
    // ticks like the other hazard checks).
    bool inFire = false, inSoulFire = false, inLava = false,
         feetInWater = false;
    {
        const auto& feetDef = block::Blocks::fromRawId(serverWorld_->getBlock(
            static_cast<int>(std::floor(px)),
            static_cast<int>(std::floor(py)),
            static_cast<int>(std::floor(pz))));
        inSoulFire = feetDef.name == "minecraft:soul_fire";
        inFire = feetDef.name == "minecraft:fire" || inSoulFire ||
                 feetDef.name == "minecraft:magma_block" ||
                 feetDef.name == "minecraft:campfire" ||
                 feetDef.name == "minecraft:soul_campfire";
        inLava = feetDef.fluid && feetDef.name.find("lava") != std::string::npos;
        feetInWater = feetDef.fluid &&
                      feetDef.name.find("water") != std::string::npos;
    }

    // Java Entity.baseTick + AbstractFireBlock.onEntityCollision +
    // setOnFireFromLava run for EVERY player, creative included.
    // PlayerEntity.setFireTicks clamps invulnerable players to <=1, so a
    // creative/spectator player shows the burn overlay only while a fire
    // source is present (no lingering 8s/15s burn). All damage calls
    // self-block for creative/spectator via damagePlayerLocked.
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        const bool fireResist = effect::has(
            playerEffects_, effect::Id::FIRE_RESISTANCE);
        const bool invulnerable = playerAbilities_.invulnerable;
        // Java order: baseTick burns fireTicks down first, then fire/lava
        // contact re-ignites later in the tick — so an invulnerable
        // player pinned at fireTicks=1 stays burning the whole time a
        // source touches them.
        const int prevFireTicks = playerFireTicks_;
        if (playerFireTicks_ > 0) {
            if (fireResist) {
                playerFireTicks_ -= 4;
                if (playerFireTicks_ < 0) playerFireTicks_ = 0;
            } else {
                if (playerFireTicks_ % 20 == 0)
                    damagePlayerLocked(1.0f, true, true,
                                       PlayerDamageKind::kFire);
                --playerFireTicks_;
            }
        }
        if (invulnerable) playerFireTicks_ = std::min(playerFireTicks_, 1);
        // FIRE_PROTECTION shortens the ignition duration via
        // transformFireDuration.
        const int fireProt = [&] {
            std::lock_guard<std::mutex> invLock(inventoryMutex_);
            return enchantment::equipmentLevel(
                playerInventory_, enchantment::FIRE_PROTECTION);
        }();
        const auto igniteTicks = [&](int seconds) {
            int ticks = seconds * 20;
            ticks -= static_cast<int>(std::floor(ticks * fireProt * 0.15f));
            return ticks;
        };
        if (inLava && !fireResist) {
            const int want = igniteTicks(15);
            if (playerFireTicks_ < want)
                playerFireTicks_ = invulnerable ? 1 : want;
        } else if (inFire && !fireResist && playerFireTicks_ <= 0) {
            playerFireTicks_ =
                invulnerable ? 1 : igniteTicks(8);
        }
        // Water extinguishes (Java isWet -> extinguish).
        if (playerFireTicks_ > 0 && (submerged || feetInWater))
            playerFireTicks_ = 0;
        // Resync on the burning boundary — the client counts the remaining
        // ticks down locally between packets. Invulnerable players are
        // pinned at 1 while a source is present, so resync every tick to
        // keep the overlay continuous.
        if ((playerFireTicks_ > 0) != (prevFireTicks > 0) ||
            (invulnerable && playerFireTicks_ > 0))
            effectsDirty_ = true;
    }

    // Java: creative/spectator players are invulnerable
    // (abilities.invulnerable) — hunger, drowning, wall and hazard damage
    // are all no-ops or self-gated for them; the fire model above already
    // ran.
    if (saveGameMode_ == "creative" || saveGameMode_ == "spectator") return;

    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        const bool fireResist = effect::has(
            playerEffects_, effect::Id::FIRE_RESISTANCE);
        // Java StatusEffectUtil.hasWaterBreathing: WATER_BREATHING or
        // CONDUIT_POWER both prevent drowning.
        const bool waterBreath =
            effect::has(playerEffects_, effect::Id::WATER_BREATHING) ||
            effect::has(playerEffects_, effect::Id::CONDUIT_POWER);
        // Java Entity.baseTick: y < -64 -> destroy(); LivingEntity.destroy
        // deals 4.0 OUT_OF_WORLD damage per tick (the End's void floor).
        // Void bypasses armor and resistance but not absorption.
        if (py < -64.0) {
            damagePlayerLocked(4.0f, false, false,
                               PlayerDamageKind::kGeneric, true);
        }
        // Java: fire/lava damage sources are fire — FIRE_RESISTANCE
        // negates them entirely.
        if ((inFire || inLava) && !fireResist) {
            if (++hazardTicks_ % 10 == 0) {
                // Java LAVA keeps exhaustion 0.1; IN_FIRE bypasses armor
                // and zeroes it (per-DamageSource exhaustion values).
                // Java AbstractFireBlock: soul fire deals 2.0 (its
                // settings damage) vs 1.0 for normal fire.
                damagePlayerLocked(inLava ? 4.0f
                                 : inSoulFire ? 2.0f : 1.0f,
                                   true, true,
                                   PlayerDamageKind::kFire, false,
                                   inLava ? 0.1f : 0.0f);
            }
        } else {
            hazardTicks_ = 0;
        }

        // The fire/fireTicks model runs earlier for every gamemode —
        // see the block above the creative early-return.
        if (insideWall) {
            // Java deals 1.0 IN_WALL damage per tick; damage i-frames halve the
            // effective rate, approximated here as one hit every 2 ticks.
            if (++suffocateTicks_ % 2 == 0) {
                damagePlayerLocked(1.0f);
            }
        } else {
            suffocateTicks_ = 0;
        }

        if (submerged && !waterBreath) {
            // Java LivingEntity.getNextAirUnderwater: air-1/tick unless
            // RESPIRATION rolls rand(respiration+1) > 0, which keeps the
            // current air (respiration I => 1/2 chance to not drain).
            int respiration = 0;
            {
                std::lock_guard<std::mutex> invLock(inventoryMutex_);
                respiration = enchantment::equipmentLevel(
                    playerInventory_, enchantment::RESPIRATION);
            }
            bool keepAir = false;
            if (respiration > 0) {
                static thread_local std::mt19937 rng(
                    std::random_device{}());
                keepAir =
                    std::uniform_int_distribution<int>(0, respiration)(rng) > 0;
            }
            if (!keepAir && --playerVitals_.air == -20) {
                playerVitals_.air = 0;
                damagePlayerLocked(2.0f, false, true);
            }
        } else if (playerVitals_.air < 300) {
            // Java getNextAirOnLand: +4/tick up to maxAir. Water breathing
            // refills air like surfacing (Java sets air to max).
            playerVitals_.air = waterBreath
                ? 300
                : std::min(300, playerVitals_.air + 4);
        }
    }

    // Java ConduitBlockEntity.givePlayersEffects: a conduit grants
    // CONDUIT_POWER (260 ticks) to players touching water within its
    // activation range (32 blocks for a minimally-framed conduit, up to
    // 96 fully framed — we use 32). Rescanned every 3s while in water;
    // Java's "surrounded by water" activation check is approximated away.
    if (serverWorld_ && ++conduitScanTicks_ >= 60) {
        conduitScanTicks_ = 0;
        const auto& feetDef = block::Blocks::fromRawId(serverWorld_->getBlock(
            static_cast<int>(std::floor(px)),
            static_cast<int>(std::floor(py)),
            static_cast<int>(std::floor(pz))));
        const bool feetInWater = feetDef.fluid &&
            feetDef.name.find("water") != std::string::npos;
        if (feetInWater || submerged) {
            const int ix = static_cast<int>(std::floor(px));
            const int iy = static_cast<int>(std::floor(py));
            const int iz = static_cast<int>(std::floor(pz));
            if (serverWorld_->containsBlockName(
                    "minecraft:conduit",
                    ix - 32, iy - 64, iz - 32,
                    ix + 32, iy + 64, iz + 32)) {
                std::string conduitMsg;
                applyPlayerEffect(effect::Id::CONDUIT_POWER, 0, 260,
                                  conduitMsg);
            }
        }
    }

    // ---- Hunger (Java HungerManager.update + movement exhaustion) ----
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        // Java PlayerEntity.increaseTravelMotionStats: swimming/submerged
        // adds 0.01 * 3D-distance, touching water adds 0.01 * horizontal,
        // on-ground sprinting adds 0.1 * horizontal (walking/sneeding/
        // climbing/fall-flying add nothing). i = round(dist*100) so the
        // per-block constants reduce to dist * factor. Sprint state comes
        // from the client's ClientCommandC2SPacket. Java routes every
        // addExhaustion through PlayerEntity.addExhaustion, which ignores
        // invulnerable (creative/spectator) players.
        const bool canExhaust = !playerAbilities_.invulnerable;
        if (hungerPosInit_ && canExhaust) {
            const double mdx = playerX_ - hungerLastX_;
            const double mdy = playerY_ - hungerLastY_;
            const double mdz = playerZ_ - hungerLastZ_;
            const double horiz = std::sqrt(mdx * mdx + mdz * mdz);
            if (submerged) {
                const double dist3 =
                    std::sqrt(mdx * mdx + mdy * mdy + mdz * mdz);
                hungerManager_.addExhaustion(0.01f * static_cast<float>(dist3));
            } else if (feetInWater) {
                hungerManager_.addExhaustion(0.01f * static_cast<float>(horiz));
            } else if (horiz > 1e-4 && playerOnGround_ &&
                       networkHandler_ && networkHandler_->isSprinting()) {
                hungerManager_.addExhaustion(0.1f * static_cast<float>(horiz));
            }
        }
        hungerLastX_ = playerX_;
        hungerLastY_ = playerY_;
        hungerLastZ_ = playerZ_;
        hungerPosInit_ = true;

        // Java HungerManager.update — exhaustion drain, saturation/food
        // regen and starvation, all gated by naturalRegeneration except
        // starvation itself.
        entity::player::HungerManager::UpdateHooks hooks;
        hooks.difficulty = difficulty_.load();
        hooks.naturalRegeneration =
            ::server::command::GameRule::getBool("naturalRegeneration", true);
        hooks.canFoodHeal = playerVitals_.health > 0.0f &&
                            playerVitals_.health < playerVitals_.maxHealth;
        hooks.health = playerVitals_.health;
        hooks.heal = [this](float amount) {
            playerVitals_.health = std::min(
                playerVitals_.maxHealth, playerVitals_.health + amount);
        };
        // Java damage(DamageSource.STARVE, 1): bypasses armor, unblockable,
        // no resistance, zero exhaustion — routes through the normal
        // damage pipeline (i-frames, totem) like LivingEntity.damage.
        hooks.starveDamage = [this](float amount) {
            damagePlayerLocked(amount, false, false,
                               PlayerDamageKind::kGeneric, false, 0.0f);
        };
        hungerManager_.update(hooks);

        // Java PlayerEntity.tickMovement peaceful branch: free heal and
        // food top-up every 20/10 ticks — also gated by
        // naturalRegeneration.
        if (difficulty_.load() == 0 && hooks.naturalRegeneration) {
            if (++peacefulTickCounter_ % 20 == 0 &&
                playerVitals_.health < playerVitals_.maxHealth) {
                playerVitals_.health = std::min(
                    playerVitals_.maxHealth, playerVitals_.health + 1.0f);
            }
            if (peacefulTickCounter_ % 10 == 0 &&
                hungerManager_.isNotFull()) {
                hungerManager_.setFoodLevel(hungerManager_.getFoodLevel() + 1);
            }
        } else {
            peacefulTickCounter_ = 0;
        }
        syncFoodVitalsLocked();
    }
    syncVitalsIfChanged();
}



void IntegratedServer::syncVitalsIfChanged() {
    item::PlayerVitals vitals;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        vitals = playerVitals_;
    }
    if (!vitalsSyncInit_ || vitals.health != lastSentVitals_.health ||
        vitals.foodLevel != lastSentVitals_.foodLevel ||
        vitals.saturation != lastSentVitals_.saturation ||
        vitals.air != lastSentVitals_.air) {
        sendVitalsUpdate();
    }
}



void IntegratedServer::sendPlayerKnockback(double attackerX, double attackerZ) {
    // Java LivingEntity.damage: d = attacker.x - x, e = attacker.z - z,
    // jittered while degenerate, then takeKnockback(attacker, 0.4, d, e).
    // The client applies the velocity math with its own velocity.
    double px = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        pz = playerZ_;
    }
    double dx = attackerX - px;
    double dz = attackerZ - pz;
    static thread_local std::mt19937 jitterRng(std::random_device{}());
    std::uniform_real_distribution<double> unit(-1.0, 1.0);
    while (dx * dx + dz * dz < 1.0e-4) {
        dx = (unit(jitterRng) - unit(jitterRng)) * 0.01;
        dz = (unit(jitterRng) - unit(jitterRng)) * 0.01;
    }
    if (!networkHandler_) return;
    auto packet = std::make_shared<
        ::network::packet::s2c::play::PlayerKnockbackS2CPacket>();
    packet->xMovement = dx;
    packet->zMovement = dz;
    packet->speed = 0.4f;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}



void IntegratedServer::sendVitalsUpdate() {
    if (!networkHandler_) return;
    item::PlayerVitals vitals;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        vitals = playerVitals_;
        lastSentVitals_ = vitals;
        vitalsSyncInit_ = true;
    }
    auto packet = std::make_shared<::network::packet::s2c::play::HealthUpdateS2CPacket>();
    packet->health = vitals.health;
    packet->food = vitals.foodLevel;
    packet->saturation = vitals.saturation;
    packet->air = vitals.air;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}



void IntegratedServer::sendInventorySync() {
    sendInventorySyncImpl(false);
}



void IntegratedServer::sendInventorySyncLocked() {
    sendInventorySyncImpl(true);
}



void IntegratedServer::sendInventorySyncImpl(bool playerStateHeld) {
    if (!networkHandler_) return;
    // Every packet round-trips through the in-memory bridge synchronously
    // (encode + decode + client dispatch on this thread), so sending all
    // slots per change is very expensive under input spam. Diff against
    // the last synced state and only send slots that actually changed.
    std::vector<std::pair<int, inventory::ItemStack>> slots;
    std::vector<inventory::ItemStack> snapshot;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        if (lastSyncedSlots_.size() != inventory::PlayerInventory::SLOT_COUNT)
            lastSyncedSlots_.assign(inventory::PlayerInventory::SLOT_COUNT, inventory::ItemStack{});
        snapshot.reserve(inventory::PlayerInventory::SLOT_COUNT);
        for (int i = 0; i < inventory::PlayerInventory::SLOT_COUNT; ++i) {
            const auto& current = playerInventory_.getSlotByIndex(i);
            snapshot.push_back(current);
            const auto& last = lastSyncedSlots_[i];
            if (current.item != last.item || current.count != last.count ||
                current.damage != last.damage) {
                lastSyncedSlots_[i] = current;
                slots.emplace_back(i, current);
            }
        }
    }
    // Java ServerPlayerEntity.onContainerSlotUpdate ->
    // INVENTORY_CHANGED.trigger(player, inventory) on every slot change.
    if (!slots.empty()) {
        server::advancement::TriggerContext ctx = playerStateHeld
            ? advancementContextLocked() : advancementContext();
        ctx.inventory = std::move(snapshot);
        fireAdvancements("inventory_changed", ctx);
    }
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    for (const auto& [slot, stack] : slots) {
        auto packet = std::make_shared<::network::packet::s2c::play::ContainerSlotUpdateS2CPacket>();
        packet->syncId = 0;
        packet->slot = slot;
        packet->stack = stack;
        networkHandler_->sendPacket(packet);
    }
}



void IntegratedServer::dropSelectedItem(bool dropAll) {
    // Java PlayerEntity.dropSelectedItem: takeInvStack(selectedSlot, n)
    // then dropItem — one item entity at the player's position.
    if (networkHandler_ && networkHandler_->gameModeId() == 3) return;
    int itemId = 0;
    int droppedCount = 0;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        const int slot = playerInventory_.getSelectedSlot();
        if (slot < 0 || slot >= inventory::PlayerInventory::HOTBAR_SIZE) return;
        inventory::ItemStack stack = playerInventory_.getSlotByIndex(slot);
        if (stack.isEmpty()) return;
        // Java PlayerEntity.dropSelectedItem: binding curse prevents
        // dropping the stack entirely.
        if (enchantment::effectiveLevel(stack, enchantment::BINDING_CURSE) > 0)
            return;
        itemId = stack.item;
        droppedCount = dropAll ? stack.count : 1;
        stack.count -= droppedCount;
        if (stack.count <= 0) stack = inventory::ItemStack();
        playerInventory_.setSlotByIndex(slot, stack);
    }
    double px = playerX_, py = playerY_, pz = playerZ_;
    float yaw = 0.0f, pitch = 0.0f;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
        yaw = playerYaw_;
        pitch = playerPitch_;
    }
    const double yawRad = yaw * (M_PI / 180.0);
    const double pitchRad = pitch * (M_PI / 180.0);
    const double pitchCos = std::cos(pitchRad);
    const std::array<double, 3> velocity = {
        -std::sin(yawRad) * pitchCos * 0.3,
        -std::sin(pitchRad) * 0.3 + 0.1,
        std::cos(yawRad) * pitchCos * 0.3};
    // Java PlayerEntity.dropItem: spawn just below eye height and launch
    // along the player's full yaw/pitch look vector.
    dropItemStack(itemId, droppedCount, px, py + 1.32, pz, velocity);
    sendInventorySync();
}

} // namespace server
