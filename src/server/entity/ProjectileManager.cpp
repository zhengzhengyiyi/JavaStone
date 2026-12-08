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
    potion->signalThrownPotion(vx, vy, vz, stack.potionType, lingering);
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



void IntegratedServer::applyPotionSplash(::world::Dimension dimension,
                                         double x, double y, double z,
                                         const std::string& potionType,
                                         bool lingering) {
    // Java ThrownPotionEntity.applySplashPotionDamage: entities within
    // getSplashRadius() (4.0 splash; lingering spawns a radius-3 cloud —
    // approximated as a one-shot 3.0 blast here) get the potion's
    // effects. Instant effects scale with proximity in Java; ours apply
    // at full strength (noted deviation).
    const double radius = lingering ? 3.0 : 4.0;
    const double radiusSq = radius * radius;
    const auto& grants = item::potionEffectsFor(potionType);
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

} // namespace server
