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


bool IntegratedServer::throwEyeOfEnder() {
    // Java: the eye only searches for strongholds in the Overworld.
    if (playerDimension_ != ::world::Dimension::Overworld) return false;
    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    // Java EyeOfEnderEntity.locateStrength: nearest stronghold within
    // ~100 chunks; locateStructure already reports the complex centre.
    static const ::world::gen::BiomeDefinition& kBiome =
        ::world::gen::BiomeRegistry::fromName("plains");
    const auto located = ::world::structure::StructureManager::locateStructure(
        "stronghold", worldSeed_,
        static_cast<int>(std::floor(px)), static_cast<int>(std::floor(pz)),
        150, [](int, int) -> const ::world::gen::BiomeDefinition& { return kBiome; });
    if (!located) return false;

    const auto* eyeDef = inventory::ItemRegistry::byIdentifier("minecraft:ender_eye");
    if (!eyeDef) return false;
    auto item = std::make_shared<entity::ItemEntity>(
        nextDroppedItemId_++, eyeDef->id, 1, px, py + 1.0, pz);
    item->signalToEnderEye(located->x, 44.0, located->z);
    {
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        droppedItems_.push_back({item, playerDimension_});
    }
    auto packet = std::make_shared<::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
    packet->entityId = item->getId();
    packet->itemId = eyeDef->id;
    packet->count = 1;
    packet->x = item->getX();
    packet->y = item->getY();
    packet->z = item->getZ();
    packet->dimension = static_cast<int>(playerDimension_);
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (networkHandler_) networkHandler_->sendPacket(packet);
    return true;
}



bool IntegratedServer::throwEnderPearl() {
    double px = 0.0, py = 0.0, pz = 0.0;
    float yaw = 0.0f, pitch = 0.0f;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
        yaw = playerYaw_; pitch = playerPitch_;
    }
    // Java ThrownEntity.setProperties(user, pitch, yaw, 0, 1.5, 1.0):
    // direction from yaw/pitch, normalized * 1.5, plus gaussian spread
    // 0.0075 per axis (divergence 1.0). Owner velocity is not tracked.
    constexpr double kPi = 3.14159265358979323846;
    const double yawR = static_cast<double>(yaw) * kPi / 180.0;
    const double pitchR = static_cast<double>(pitch) * kPi / 180.0;
    double dx = -std::sin(yawR) * std::cos(pitchR);
    double dy = -std::sin(pitchR);
    double dz = std::cos(yawR) * std::cos(pitchR);
    const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (len <= 0.0) return false;
    dx /= len; dy /= len; dz /= len;
    static thread_local std::mt19937 rng(std::random_device{}());
    std::normal_distribution<double> gauss(0.0, 0.0075);
    const double speed = 1.5;
    const double vx = (dx + gauss(rng)) * speed;
    const double vy = (dy + gauss(rng)) * speed;
    const double vz = (dz + gauss(rng)) * speed;

    const auto* pearlDef =
        inventory::ItemRegistry::byIdentifier("minecraft:ender_pearl");
    if (!pearlDef) return false;
    // Java spawns at owner eye height - 0.1 (1.62 - 0.1 = 1.52).
    std::int32_t entityId;
    {
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        entityId = nextDroppedItemId_++;
    }
    auto pearl = std::make_shared<entity::ItemEntity>(
        entityId, pearlDef->id, 1, px, py + 1.52, pz);
    pearl->signalThrownPearl(vx, vy, vz);
    {
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        droppedItems_.push_back({pearl, playerDimension_});
    }
    auto packet = std::make_shared<
        ::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
    packet->entityId = entityId;
    packet->itemId = pearlDef->id;
    packet->count = 1;
    packet->x = pearl->getX();
    packet->y = pearl->getY();
    packet->z = pearl->getZ();
    packet->dimension = static_cast<int>(playerDimension_);
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (networkHandler_) networkHandler_->sendPacket(packet);
    return true;
}



bool IntegratedServer::throwPotion(const inventory::ItemStack& stack) {
    double px = 0.0, py = 0.0, pz = 0.0;
    float yaw = 0.0f, pitch = 0.0f;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
        yaw = playerYaw_; pitch = playerPitch_;
    }
    // Java ThrowableItemEntity.setProperties: same launch math as the
    // ender pearl — direction * 1.5 + gaussian spread (divergence 1.0).
    constexpr double kPi = 3.14159265358979323846;
    const double yawR = static_cast<double>(yaw) * kPi / 180.0;
    const double pitchR = static_cast<double>(pitch) * kPi / 180.0;
    double dx = -std::sin(yawR) * std::cos(pitchR);
    double dy = -std::sin(pitchR);
    double dz = std::cos(yawR) * std::cos(pitchR);
    const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (len <= 0.0) return false;
    dx /= len; dy /= len; dz /= len;
    static thread_local std::mt19937 rng(std::random_device{}());
    std::normal_distribution<double> gauss(0.0, 0.0075);
    const double speed = 1.5;
    const double vx = (dx + gauss(rng)) * speed;
    const double vy = (dy + gauss(rng)) * speed;
    const double vz = (dz + gauss(rng)) * speed;

    const auto* def = inventory::ItemRegistry::byId(stack.item);
    if (!def) return false;
    const bool lingering =
        def->identifier == "minecraft:lingering_potion";
    std::int32_t entityId;
    {
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        entityId = nextDroppedItemId_++;
    }
    auto potion = std::make_shared<entity::ItemEntity>(
        entityId, def->id, 1, px, py + 1.52, pz);
    potion->signalThrownPotion(vx, vy, vz, stack.potionType, lingering,
                               stack.customPotionEffects);
    {
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        droppedItems_.push_back({potion, playerDimension_});
    }
    auto packet = std::make_shared<
        ::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
    packet->entityId = entityId;
    packet->itemId = def->id;
    packet->count = 1;
    packet->x = potion->getX();
    packet->y = potion->getY();
    packet->z = potion->getZ();
    packet->dimension = static_cast<int>(playerDimension_);
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (networkHandler_) networkHandler_->sendPacket(packet);
    return true;
}



bool IntegratedServer::throwItemEntity(const std::string& kind) {
    double px = 0.0, py = 0.0, pz = 0.0;
    float yaw = 0.0f, pitch = 0.0f;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
        yaw = playerYaw_; pitch = playerPitch_;
    }
    // Java ThrowableItemEntity.setProperties: same launch math as the
    // ender pearl — direction * 1.5 + gaussian spread (divergence 1.0).
    constexpr double kPi = 3.14159265358979323846;
    const double yawR = static_cast<double>(yaw) * kPi / 180.0;
    const double pitchR = static_cast<double>(pitch) * kPi / 180.0;
    double dx = -std::sin(yawR) * std::cos(pitchR);
    double dy = -std::sin(pitchR);
    double dz = std::cos(yawR) * std::cos(pitchR);
    const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (len <= 0.0) return false;
    dx /= len; dy /= len; dz /= len;
    static thread_local std::mt19937 rng(std::random_device{}());
    std::normal_distribution<double> gauss(0.0, 0.0075);
    const double speed = 1.5;
    const double vx = (dx + gauss(rng)) * speed;
    const double vy = (dy + gauss(rng)) * speed;
    const double vz = (dz + gauss(rng)) * speed;

    const std::string itemId = kind == "snowball" ? "minecraft:snowball"
        : kind == "egg" ? "minecraft:egg"
        : "minecraft:experience_bottle";
    const auto* def = inventory::ItemRegistry::byIdentifier(itemId);
    if (!def) return false;
    std::int32_t entityId;
    {
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        entityId = nextDroppedItemId_++;
    }
    auto thrown = std::make_shared<entity::ItemEntity>(
        entityId, def->id, 1, px, py + 1.52, pz);
    thrown->signalThrownItem(vx, vy, vz, kind);
    {
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        droppedItems_.push_back({thrown, playerDimension_});
    }
    auto packet = std::make_shared<
        ::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
    packet->entityId = entityId;
    packet->itemId = def->id;
    packet->count = 1;
    packet->x = thrown->getX();
    packet->y = thrown->getY();
    packet->z = thrown->getZ();
    packet->dimension = static_cast<int>(playerDimension_);
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (networkHandler_) networkHandler_->sendPacket(packet);
    return true;
}

void IntegratedServer::applyPotionSplash(
    ::world::Dimension dimension, double x, double y, double z,
    const std::string& potionType, bool lingering,
    const std::vector<inventory::ItemStack::CustomPotionEffect>& customEffects) {
    // Java ThrownPotionEntity.applySplashPotionDamage: entities within
    // getSplashRadius() (4.0 splash; lingering spawns a radius-3 cloud —
    // approximated as a one-shot 3.0 blast here) get the potion's
    // effects. Instant effects scale with proximity in Java; ours apply
    // at full strength (noted deviation).
    const double radius = lingering ? 3.0 : 4.0;
    const double radiusSq = radius * radius;
    // Registry effects + CustomPotionEffects (Java PotionUtil.getPotionEffects).
    std::vector<item::PotionEffectGrant> grantsVec =
        item::potionEffectsFor(potionType);
    for (const auto& c : customEffects)
        grantsVec.push_back({c.id, c.amplifier, c.durationTicks});
    const auto& grants = grantsVec;
    if (grants.empty()) return;

    // Player first (only when the splash is in their dimension).
    // applyPlayerEffect takes playerStateMutex_ itself — read the
    // position under the lock, release, then apply.
    bool playerInRange = false;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (dimension == playerDimension_) {
            const double dx = playerX_ - x;
            const double dy = (playerY_ + 0.9) - y;
            const double dz = playerZ_ - z;
            playerInRange =
                dx * dx + dy * dy + dz * dz <= radiusSq;
        }
    }
    if (playerInRange) {
        for (const auto& g : grants) {
            std::string msg;
            applyPlayerEffect(g.id, g.amplifier, g.durationTicks, msg);
        }
        sendEffectsUpdate();
    }

    // Animals: instant effects only (no mob status-effect system);
    // damage/heal scale with proximity like Java's instant effects.
    std::lock_guard<std::mutex> lock(animalsMutex_);
    for (auto& [id, animal] : animals_) {
        if (!animal || animal->isDead() ||
            animal->getDimension() != dimension) continue;
        const double dx = animal->getX() - x;
        const double dy = (animal->getY() + 0.9) - y;
        const double dz = animal->getZ() - z;
        const double distSq = dx * dx + dy * dy + dz * dz;
        if (distSq > radiusSq) continue;
        const double dist = std::sqrt(distSq);
        const float proximity = static_cast<float>(
            std::max(0.0, 1.0 - dist / radius));
        for (const auto& g : grants) {
            const int shift = g.amplifier > 8 ? 8 : g.amplifier;
            switch (g.id) {
            case effect::Id::INSTANT_DAMAGE:
                animal->damage(static_cast<float>(6 << shift) * proximity);
                break;
            case effect::Id::INSTANT_HEALTH: {
                const float heal = static_cast<float>(4 << shift) * proximity;
                if (heal > 0.0f)
                    animal->setHealth(std::min(animal->getMaxHealth(),
                                               animal->getHealth() + heal));
                break;
            }
            default:
                break; // timed effects need a mob effect system
            }
        }
    }
}

// ---- Firework rockets (Java FireworkEntity + FireworkItem) --------------

void IntegratedServer::launchFireworkRocket(
    bool attached, const inventory::ItemStack& stack,
    double x, double y, double z) {
    PendingFireworkRocket rocket;
    rocket.attached = attached;
    rocket.x = x;
    rocket.y = y;
    rocket.z = z;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        rocket.dimension = playerDimension_;
    }
    // Java FireworkEntity ctor: lifeTime = 10*(1+Flight) + rand(6) +
    // rand(7); free rockets spawn with gaussian*0.001 xz drift and 0.05 up.
    const int flight = std::clamp(stack.fireworkFlight, 0, 3);
    static thread_local std::mt19937 rng(std::random_device{}());
    std::normal_distribution<double> gauss(0.0, 1.0);
    std::uniform_int_distribution<int> dist6(0, 5);
    std::uniform_int_distribution<int> dist7(0, 6);
    rocket.vx = gauss(rng) * 0.001;
    rocket.vz = gauss(rng) * 0.001;
    rocket.ticksLeft = 10 * (1 + flight) + dist6(rng) + dist7(rng);
    rocket.explosionCount =
        static_cast<int>(stack.fireworkExplosions.size());
    std::lock_guard<std::mutex> lock(fireworkRocketsMutex_);
    fireworkRockets_.push_back(rocket);
}

void IntegratedServer::tickFireworkRockets() {
    std::vector<PendingFireworkRocket> expired;
    {
        std::lock_guard<std::mutex> lock(fireworkRocketsMutex_);
        auto& rockets = fireworkRockets_;
        std::size_t out = 0;
        for (auto& rocket : rockets) {
            if (!rocket.attached) {
                // Java FireworkEntity.tick non-attached branch: horizontal
                // speed grows 15%/tick, gravity-like 0.04 vy, then move.
                rocket.vx *= 1.15;
                rocket.vz *= 1.15;
                rocket.vy += 0.04;
                rocket.x += rocket.vx;
                rocket.y += rocket.vy;
                rocket.z += rocket.vz;
            }
            // Attached rockets mirror the shooter — the burst reads the
            // player position at expiry, so nothing to simulate.
            if (--rocket.ticksLeft <= 0) {
                expired.push_back(rocket);
                continue;
            }
            rockets[out++] = rocket;
        }
        rockets.resize(out);
    }
    for (const auto& rocket : expired) explodeFireworkRocket(rocket);
}

void IntegratedServer::explodeFireworkRocket(
    const PendingFireworkRocket& rocket) {
    const int explosions = rocket.explosionCount;
    if (explosions <= 0) return;   // plain rocket: POOF burst, no damage
    // Java FireworkEntity.explode: burst damage f = 5 + 2*explosions. The
    // shooter takes the flat amount unconditionally; other living
    // entities within 5 blocks take f*sqrt((5-dist)/5) and need line of
    // sight (feet or mid-body ray reaching the target).
    const float burstDamage = 5.0f + static_cast<float>(explosions) * 2.0f;

    double bx = rocket.x, by = rocket.y, bz = rocket.z;
    bool attachedToPlayer = false;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        attachedToPlayer =
            rocket.attached && rocket.dimension == playerDimension_;
        if (attachedToPlayer) {
            bx = playerX_;
            by = playerY_;
            bz = playerZ_;
        }
    }
    world::ServerWorld* burstWorld = nullptr;
    if (rocket.dimension == ::world::Dimension::Nether)
        burstWorld = netherWorld_.get();
    else if (rocket.dimension == ::world::Dimension::End)
        burstWorld = endWorld_.get();
    else
        burstWorld = overworldWorld_.get();

    // Java ProjectileUtil rayTrace(ShapeType.COLLIDER) approximated by
    // sampling the segment for solid non-fluid blocks (same rule as
    // Explosion's exposure check).
    const auto losClear = [&](double tx, double ty, double tz) {
        if (!burstWorld) return true;
        const double dx = tx - bx, dy = ty - by, dz = tz - bz;
        const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (dist < 1.0e-4) return true;
        const int steps = std::max(1, static_cast<int>(std::ceil(dist / 0.25)));
        for (int i = 1; i < steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            const int cx = static_cast<int>(std::floor(bx + dx * t));
            const int cy = static_cast<int>(std::floor(by + dy * t));
            const int cz = static_cast<int>(std::floor(bz + dz * t));
            const auto& def = block::Blocks::fromRawId(
                burstWorld->getBlock(cx, cy, cz));
            if (def.solid && !def.fluid) return false;
        }
        return true;
    };

    // Player damage: attached rockets deal the flat self-hit (Java
    // shooter.damage — the shooter is skipped by the radius loop);
    // free rockets catch the player with the radius falloff like any
    // other LivingEntity. damagePlayerLocked self-gates gamemode and
    // the hurt-resistant timer.
    {
        float playerDamage = 0.0f;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            if (rocket.dimension == playerDimension_) {
                if (attachedToPlayer) {
                    playerDamage = burstDamage;
                } else {
                    const double dx = playerX_ - bx;
                    const double dy = playerY_ - by;
                    const double dz = playerZ_ - bz;
                    const double dist =
                        std::sqrt(dx * dx + dy * dy + dz * dz);
                    if (dist <= 5.0 &&
                        (losClear(playerX_, playerY_, playerZ_) ||
                         losClear(playerX_, playerY_ + 0.9, playerZ_))) {
                        playerDamage = burstDamage * static_cast<float>(
                            std::sqrt(std::max(0.0, (5.0 - dist) / 5.0)));
                    }
                }
            }
        }
        float appliedDamage = 0.0f;
        if (playerDamage > 0.0f) {
            {
                std::lock_guard<std::mutex> lock(playerStateMutex_);
                // Java fireworks ProjectileDamageSource: exhaustion 0.1.
                appliedDamage = damagePlayerLocked(
                    playerDamage, true, true, PlayerDamageKind::kGeneric,
                    false, 0.1f);
            }
            syncVitalsIfChanged();
            // Java: the rocket is the damage entity — landed hits apply
            // the base 0.4 takeKnockback away from the burst.
            if (appliedDamage > 0.0f) sendPlayerKnockback(bx, bz);
        }
    }

    // Animals within 5 blocks take the same falloff damage (Java
    // getNonSpectatingEntities(LivingEntity) — the player isn't in
    // animals_, and the shooter has no animal entry anyway).
    std::vector<::network::packet::s2c::play::EntityDamageS2CPacket>
        damagePackets;
    std::vector<std::tuple<std::string, double, double, double, float>>
        deadLoot;
    {
        std::lock_guard<std::mutex> animalsLock(animalsMutex_);
        for (auto& [entityId, animal] : animals_) {
            if (!animal || animal->isDead() ||
                animal->getDimension() != rocket.dimension)
                continue;
            const double ex = animal->getX();
            const double ey = animal->getY();
            const double ez = animal->getZ();
            const double dx = ex - bx, dy = ey - by, dz = ez - bz;
            const double distSq = dx * dx + dy * dy + dz * dz;
            if (distSq > 25.0) continue;
            const Math::Box bounds = animal->getBoundingBox();
            const double midY = (bounds.y1 + bounds.y2) * 0.5;
            if (!losClear(ex, ey, ez) && !losClear(ex, midY, ez)) continue;
            const double dist = std::sqrt(distSq);
            const float damage = burstDamage * static_cast<float>(
                std::sqrt(std::max(0.0, (5.0 - dist) / 5.0)));
            if (damage <= 0.0f || !animal->damage(damage)) continue;

            ::network::packet::s2c::play::EntityDamageS2CPacket packet;
            packet.entityId = entityId;
            packet.health = animal->getHealth();
            packet.dead = animal->isDead();
            packet.x = animal->getX();
            packet.y = animal->getY();
            packet.z = animal->getZ();
            packet.velocityX = animal->getVelocityX();
            packet.velocityY = animal->getVelocityY();
            packet.velocityZ = animal->getVelocityZ();
            packet.damage = damage;
            packet.fireTicks = animal->getBurnTicks();
            damagePackets.push_back(packet);
            if (animal->isDead()) {
                if (const auto* type = animal->getType()) {
                    deadLoot.emplace_back(type->identifier,
                                          animal->getX(),
                                          animal->getY() + 0.5,
                                          animal->getZ(),
                                          mobExperiencePoints(*type));
                }
            }
        }
    }
    for (const auto& packet : damagePackets) {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(
            std::make_shared<
                ::network::packet::s2c::play::EntityDamageS2CPacket>(packet));
    }
    for (const auto& [name, lx, ly, lz, xp] : deadLoot) {
        dropEntityLoot(name, lx, ly, lz);
        if (xp > 0.0f)
            spawnExperienceOrbs(lx, ly, lz, static_cast<int>(xp),
                                rocket.dimension);
    }
}

} // namespace server
