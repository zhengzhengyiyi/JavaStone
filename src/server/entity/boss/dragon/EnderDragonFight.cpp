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

void IntegratedServer::ensureEndDragonFight() {
    world::ServerWorld* end = ensureWorld(::world::Dimension::End);
    if (!end) return;
    // Java EnderDragonFight: once the exit portal exists the fight is over.
    // The portal lives at the world origin; getBlock generates its chunk.
    const std::uint16_t portalId = static_cast<std::uint16_t>(
        block::Blocks::fromName("minecraft:end_portal").id);
    for (int y = 140; y >= 30; --y) {
        if (end->getBlock(0, y, 0) == portalId) return;   // fight already won
    }
    const int dragonType = ::entity::EntityTypes::idForIdentifier(
        "minecraft:ender_dragon");
    const int crystalType = ::entity::EntityTypes::idForIdentifier(
        "minecraft:ender_crystal");
    bool dragonExists = false;
    bool crystalsExist = false;
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        for (const auto& [id, animal] : animals_) {
            if (!animal || animal->isDead() ||
                animal->getDimension() != ::world::Dimension::End) continue;
            if (animal->getTypeId() == dragonType) dragonExists = true;
            if (crystalType >= 0 && animal->getTypeId() == crystalType)
                crystalsExist = true;
        }
    }
    if (!dragonExists) {
        // The fountain structure (bedrock bowl, torches, column) is part of
        // the main island from fight start; only the end_portal cells wait
        // for dragonKilled.
        generateEndFountain(false);
        // Java spawnDragon: the dragon appears near the fight origin and
        // begins its circling flight; place it above the main island.
        const int surfaceY = ::world::ChunkSerializer::endSurfaceY(worldSeed_, 0, 0);
        const double spawnY = surfaceY > 0 ? surfaceY + 30.0 : 85.0;
        std::int32_t entityId = 0;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            entityId = 2000000000;
            while (animals_.find(entityId) != animals_.end()) ++entityId;
            auto dragon = std::make_shared<entity::PassiveAnimalEntity>(
                dragonType, entityId, 0.0, spawnY, 0.0);
            dragon->setDimension(::world::Dimension::End);
            animals_.emplace(entityId, std::move(dragon));
        }
        // Java EnderDragonEntity.onSummoned -> SUMMONED_ENTITY.trigger.
        {
            std::lock_guard<std::mutex> lock(summonMutex_);
            pendingSummonedEntity_ = "minecraft:ender_dragon";
        }
        dragonMinds_[entityId] =
            std::make_unique<server::EnderDragonBrain>(worldSeed_);
        {
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) {
                auto packet = std::make_shared<::network::packet::s2c::play::EntitySpawnS2CPacket>();
                packet->id = entityId;
                packet->x = 0.0; packet->y = spawnY; packet->z = 0.0;
                packet->entityData = dragonType;
                packet->dimension = static_cast<int>(::world::Dimension::End);
                networkHandler_->sendPacket(packet);
            }
        }
        // Java EnderDragonFight.showDragon or bossEvent: the fight's boss bar
        // appears as soon as the dragon spawns.
        dragonBossBarHealth_ = -1.0f;
        sendDragonBossBarAdd(1.0f);
    } else if (!dragonBossBarSent_) {
        // Fight already running (e.g. rejoin): re-add the boss bar like
        // Java's EnderDragonFight re-showing it on fight load.
        std::lock_guard<std::mutex> lock(animalsMutex_);
        for (const auto& [id, animal] : animals_) {
            if (animal && !animal->isDead() &&
                animal->getTypeId() == dragonType &&
                animal->getDimension() == ::world::Dimension::End) {
                const float fraction = animal->getMaxHealth() > 0.0f
                    ? animal->getHealth() / animal->getMaxHealth() : 1.0f;
                sendDragonBossBarAdd(fraction);
                break;
            }
        }
    }
    // Java EndSpikeFeature.generateSpike: EVERY spike gets an
    // EnderCrystalEntity on its bedrock cap at (cx+0.5, height+1, cz+0.5);
    // only the two guarded spikes additionally get the iron-bar cage.
    // Crystals are independent of the dragon — spawn them whenever none
    // exist (first visit or a world whose crystals were lost).
    if (crystalType >= 0 && !crystalsExist) {
        Random crystalYawRand(worldSeed_);
        for (const auto& spike : ::world::ChunkSerializer::endSpikes(worldSeed_)) {
            const double cx = spike.centerX + 0.5;
            const double cy = spike.height + 1.0;
            const double cz = spike.centerZ + 0.5;
            const float yaw = static_cast<float>(crystalYawRand.nextFloat() * 360.0);
            std::int32_t crystalId = 0;
            {
                std::lock_guard<std::mutex> lock(animalsMutex_);
                crystalId = 2000000000;
                while (animals_.find(crystalId) != animals_.end()) ++crystalId;
                // Spike crystals rest on the bedrock cap -> SHOW_BOTTOM.
                auto crystal = std::make_shared<entity::EndCrystalEntity>(
                    crystalType, crystalId, cx, cy, cz);
                crystal->setShowBottom(crystalShowBottom(
                    ::world::Dimension::End, cx, cy, cz));
                crystal->setDimension(::world::Dimension::End);
                crystal->setPosition(cx, cy, cz, yaw, 0.0f);
                animals_.emplace(crystalId, std::move(crystal));
            }
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) {
                auto packet = std::make_shared<::network::packet::s2c::play::EntitySpawnS2CPacket>();
                packet->id = crystalId;
                packet->x = cx; packet->y = cy; packet->z = cz;
                packet->entityData = crystalType;
                packet->dimension = static_cast<int>(::world::Dimension::End);
                packet->showBottom = crystalShowBottom(
                    ::world::Dimension::End, cx, cy, cz);
                networkHandler_->sendPacket(packet);
            }
        }
    }
}



void IntegratedServer::sendDragonBossBarAdd(float fraction) {
    // Java EnderDragonFight adds a pink "Ender Dragon" boss bar when the
    // fight starts (BossBarManager.add with Color.PINK).
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (!networkHandler_) return;
    auto packet = std::make_shared<::network::packet::s2c::play::BossBarS2CPacket>();
    packet->uuid = 0x454E4445524444LL;   // "ENDERDD"
    packet->action = ::network::packet::s2c::play::BossBarS2CPacket::ADD;
    packet->title = "Ender Dragon";
    packet->health = std::clamp(fraction, 0.0f, 1.0f);
    packet->color = ::network::packet::s2c::play::BossBarS2CPacket::PINK;
    packet->style = ::network::packet::s2c::play::BossBarS2CPacket::PROGRESS;
    networkHandler_->sendPacket(packet);
    dragonBossBarSent_ = true;
    dragonBossBarHealth_ = packet->health;
}



void IntegratedServer::sendDragonBossBarProgress(float health, float maxHealth) {
    if (!dragonBossBarSent_ || maxHealth <= 0.0f) return;
    const float fraction = std::clamp(health / maxHealth, 0.0f, 1.0f);
    if (std::fabs(fraction - dragonBossBarHealth_) < 0.001f) return;
    dragonBossBarHealth_ = fraction;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (!networkHandler_) return;
    auto packet = std::make_shared<::network::packet::s2c::play::BossBarS2CPacket>();
    packet->uuid = 0x454E4445524444LL;
    packet->action = ::network::packet::s2c::play::BossBarS2CPacket::UPDATE_PROGRESS;
    packet->health = fraction;
    networkHandler_->sendPacket(packet);
}



void IntegratedServer::sendDragonBossBarRemove() {
    dragonBossBarSent_ = false;
    dragonBossBarHealth_ = -1.0f;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (!networkHandler_) return;
    auto packet = std::make_shared<::network::packet::s2c::play::BossBarS2CPacket>();
    packet->uuid = 0x454E4445524444LL;
    packet->action = ::network::packet::s2c::play::BossBarS2CPacket::REMOVE;
    networkHandler_->sendPacket(packet);
}



void IntegratedServer::generateEndFountain(bool withPortal) {
    // Java EndPortalFeature at EndPortalFeature.ORIGIN (0,0): a 5x5 bedrock
    // ring around a 3x3 end_portal sunk one block into the terrain, with
    // a bedrock column and wall torches on top. The fountain structure is
    // placed when the dragon fight starts; the end_portal cells are only
    // filled on dragonKilled (EnderDragonFight.dragonKilled), like Java.
    world::ServerWorld* end = ensureWorld(::world::Dimension::End);
    if (!end) return;
    const std::uint16_t portalId = static_cast<std::uint16_t>(
        block::Blocks::fromName("minecraft:end_portal").id);
    const std::uint16_t airId = static_cast<std::uint16_t>(block::BlockId::AIR);
    const std::uint16_t endStoneId = static_cast<std::uint16_t>(block::BlockId::END_STONE);
    const std::uint16_t bedrockId = static_cast<std::uint16_t>(block::BlockId::BEDROCK);

    // Java EnderDragonFight stores exitPortalLocation once it is found
    // and re-runs EndPortalFeature at that fixed position — the bowl is
    // never rebuilt. Detect an existing fountain by its bedrock column
    // (4 high over a bedrock base, rim bedrock at ±3, inner cell AIR or
    // end_portal) so kills and rejoins neither stack a second bowl one
    // block lower nor reseal an open exit portal.
    int posY = -1;
    bool portalOpen = false;
    {
        const int surface = ::world::ChunkSerializer::endSurfaceY(worldSeed_, 0, 0);
        for (int y = surface + 40; y >= surface - 45 && posY < 0; --y) {
            if (end->getBlock(0, y, 0) != bedrockId) continue;
            const int candidate = y - 3;   // column top = posY + 3
            if (candidate <= 0) continue;
            const auto rim = end->getBlock(3, candidate, 0);
            const auto inner = end->getBlock(1, candidate, 0);
            if (rim == bedrockId && (inner == portalId || inner == airId)) {
                posY = candidate;
                portalOpen = inner == portalId;
            }
        }
    }
    if (posY >= 0) {
        endFountainPosY_ = posY;
        if (withPortal && !portalOpen) {
            // EnderDragonFight.dragonKilled -> EndPortalFeature(open=true):
            // only the inner cells become end_portal; the bedrock center
            // column and torches are already in place.
            std::vector<std::array<int, 3>> updates;
            for (int bz = -2; bz <= 2; ++bz) {
                for (int bx = -2; bx <= 2; ++bx) {
                    if (bx * bx + bz * bz > 6) continue;   // bl: d^2 <= 2.5^2
                    if (bx == 0 && bz == 0) continue;      // center column
                    if (end->getBlock(bx, posY, bz) == portalId) continue;
                    if (!end->setBlock(bx, posY, bz, portalId)) continue;
                    updates.push_back({bx, posY, bz});
                }
            }
            for (const auto& u : updates)
                sendBlockUpdate(u[0], u[1], u[2], end->getBlock(u[0], u[1], u[2]),
                                ::world::Dimension::End);
        }
        return;
    }

    // exitPortalLocation = topPosition(MOTION_BLOCKING_NO_LEAVES).down(),
    // then keep moving down while standing on bedrock. endSurfaceY returns
    // the first air above ground, so the solid top is one below it.
    posY = ::world::ChunkSerializer::endSurfaceY(worldSeed_, 0, 0) - 1;
    if (posY <= 0) posY = 63;
    while (end->getBlock(0, posY, 0) == bedrockId && posY > 1) --posY;
    endFountainPosY_ = posY;

    std::vector<std::array<int, 3>> updates;  // x, y, z of changed cells
    auto place = [&](int x, int y, int z, std::uint16_t id) {
        if (end->getBlock(x, y, z) == id) return;
        if (!end->setBlock(x, y, z, id)) return;
        updates.push_back({x, y, z});
    };
    const double px = 0.0, py = static_cast<double>(posY), pz = 0.0;
    for (int bz = -4; bz <= 4; ++bz) {
        for (int bx = -4; bx <= 4; ++bx) {
            for (int by = posY - 1; by <= posY + 32; ++by) {
                const double dx = bx - px, dy = by - py, dz = bz - pz;
                const double d25 = dx * dx + dy * dy + dz * dz;
                const bool bl = d25 <= 2.5 * 2.5;
                if (!bl && d25 > 3.5 * 3.5) continue;
                if (by < posY) {
                    place(bx, by, bz, bl ? bedrockId : endStoneId);
                } else if (by > posY) {
                    place(bx, by, bz, static_cast<std::uint16_t>(block::BlockId::AIR));
                } else {
                    // Java EndPortalFeature(open=false) leaves the inner
                    // cells as AIR — the closed fountain is an open pit;
                    // open=true fills them with end_portal on dragonKilled.
                    const std::uint16_t inner =
                        withPortal ? portalId
                                   : static_cast<std::uint16_t>(block::BlockId::AIR);
                    place(bx, by, bz, bl ? inner : bedrockId);
                }
            }
        }
    }
    for (int i = 0; i < 4; ++i)
        place(0, posY + i, 0, bedrockId);
    // Wall torches on the four sides at pos.up(2), facing outward.
    static const char* kTorchFacing[] = {"south", "west", "north", "east"};
    static const int kTorchDX[] = {0, -1, 0, 1};
    static const int kTorchDZ[] = {1, 0, -1, 0};
    for (int i = 0; i < 4; ++i) {
        const std::uint16_t t = static_cast<std::uint16_t>(block::Blocks::stateId(
            "minecraft:wall_torch",
            {{"face", "wall"}, {"facing", kTorchFacing[i]}}));
        place(kTorchDX[i], posY + 2, kTorchDZ[i], t);
    }
    for (const auto& u : updates)
        sendBlockUpdate(u[0], u[1], u[2], end->getBlock(u[0], u[1], u[2]),
                        ::world::Dimension::End);
}



void IntegratedServer::generateEndGateway() {
    // Java EnderDragonFight.generateNewEndGateway: pop the last index of
    // the seed-shuffled 0..19 list and place EndGatewayFeature there.
    world::ServerWorld* end = ensureWorld(::world::Dimension::End);
    if (!end) return;
    if (endGatewayOrder_.empty()) {
        endGatewayOrder_.resize(20);
        for (int i = 0; i < 20; ++i) endGatewayOrder_[i] = i;
        // Collections.shuffle(list, new Random(world.getSeed())):
        // Fisher-Yates from the back with java.util.Random.
        Random rng(worldSeed_);
        for (int i = 19; i > 0; --i)
            std::swap(endGatewayOrder_[i],
                      endGatewayOrder_[rng.nextInt(i + 1)]);
    }
    if (endGatewayOrder_.empty()) return;
    const int i = endGatewayOrder_.back();
    endGatewayOrder_.pop_back();
    const int gx = static_cast<int>(std::floor(
        96.0 * std::cos(2.0 * (-M_PI + 0.15707963267948966 * i))));
    const int gz = static_cast<int>(std::floor(
        96.0 * std::sin(2.0 * (-M_PI + 0.15707963267948966 * i))));
    const int gy = 75;

    // Java EndGatewayFeature.generate: iterate a 3x5x3 box; center is
    // END_GATEWAY, y==cy plane is AIR, |dy|==2 center column is BEDROCK,
    // plan corners (and all |dy|==2) are AIR, remaining edge cells
    // (|dy|==1, on exactly one axis) are BEDROCK.
    const std::uint16_t gatewayId = static_cast<std::uint16_t>(
        block::Blocks::fromName("minecraft:end_gateway").id);
    const std::uint16_t bedrockId = static_cast<std::uint16_t>(block::BlockId::BEDROCK);
    const std::uint16_t airId = static_cast<std::uint16_t>(block::BlockId::AIR);
    std::vector<std::array<int, 3>> updates;
    auto place = [&](int x, int y, int z, std::uint16_t id) {
        if (end->getBlock(x, y, z) == id) return;
        if (!end->setBlock(x, y, z, id)) return;
        updates.push_back({x, y, z});
    };
    for (int by = gy - 2; by <= gy + 2; ++by) {
        for (int bz = gz - 1; bz <= gz + 1; ++bz) {
            for (int bx = gx - 1; bx <= gx + 1; ++bx) {
                const bool xc = bx == gx, yc = by == gy, zc = bz == gz;
                const bool dy2 = std::abs(by - gy) == 2;
                if (xc && yc && zc) place(bx, by, bz, gatewayId);
                else if (yc) place(bx, by, bz, airId);
                else if (dy2 && xc && zc) place(bx, by, bz, bedrockId);
                else if ((!xc && !zc) || dy2) place(bx, by, bz, airId);
                else place(bx, by, bz, bedrockId);
            }
        }
    }
    for (const auto& u : updates)
        sendBlockUpdate(u[0], u[1], u[2], end->getBlock(u[0], u[1], u[2]),
                        ::world::Dimension::End);
}



const server::DragonFightHooks& IntegratedServer::dragonHooks() {
    if (dragonHooksInit_) return dragonHooks_;
    dragonHooksInit_ = true;
    dragonHooks_.getBlock = [this](int x, int y, int z) -> std::uint16_t {
        world::ServerWorld* end = ensureWorld(::world::Dimension::End);
        return end ? end->getBlock(x, y, z)
                   : static_cast<std::uint16_t>(block::BlockId::AIR);
    };
    dragonHooks_.setBlock = [this](int x, int y, int z,
                                   std::uint16_t id) -> bool {
        world::ServerWorld* end = ensureWorld(::world::Dimension::End);
        if (!end || !end->setBlock(x, y, z, id)) return false;
        sendBlockUpdate(x, y, z, id, ::world::Dimension::End);
        return true;
    };
    dragonHooks_.nodeSurfaceY = [this](int x, int z) -> int {
        return ::world::ChunkSerializer::endSurfaceY(worldSeed_, x, z);
    };
    dragonHooks_.topMotionY = [this](int x, int z) -> int {
        // MOTION_BLOCKING_NO_LEAVES: highest solid non-leaves block in
        // the column, scanning the live End world top-down.
        world::ServerWorld* end = ensureWorld(::world::Dimension::End);
        if (!end) return 0;
        for (int y = 255; y >= 0; --y) {
            const std::uint16_t id = end->getBlock(x, y, z);
            if (id == static_cast<std::uint16_t>(block::BlockId::AIR))
                continue;
            const auto& def = block::Blocks::fromRawId(id);
            if (def.solid && !def.fluid) return y;
        }
        return 0;
    };
    // NOTE: animal-state hooks (aliveEndCrystals/nearestEndCrystal and
    // everything reached through notifyCrystalDestroyed) run while the
    // caller already holds animalsMutex_ — they must not lock it again.
    dragonHooks_.aliveEndCrystals = [this]() -> int {
        int count = 0;
        for (const auto& [id, animal] : animals_) {
            (void)id;
            if (!animal || animal->isDead() ||
                animal->getDimension() != ::world::Dimension::End) continue;
            const auto* type = animal->getType();
            if (type && type->identifier == "minecraft:ender_crystal")
                ++count;
        }
        return count;
    };
    dragonHooks_.nearestEndCrystal =
        [this](double x, double y, double z)
        -> std::optional<std::pair<std::int32_t, Math::Vec3d>> {
        std::optional<std::pair<std::int32_t, Math::Vec3d>> best;
        double bestD2 = 32.0 * 32.0;
        for (const auto& [id, animal] : animals_) {
            if (!animal || animal->isDead() ||
                animal->getDimension() != ::world::Dimension::End) continue;
            const auto* type = animal->getType();
            if (!type || type->identifier != "minecraft:ender_crystal")
                continue;
            const double dx = animal->getX() - x;
            const double dy = animal->getY() - y;
            const double dz = animal->getZ() - z;
            if (std::abs(dx) > 32.0 || std::abs(dy) > 32.0 ||
                std::abs(dz) > 32.0) continue;
            const double d2 = dx * dx + dy * dy + dz * dz;
            if (d2 < bestD2) {
                bestD2 = d2;
                best = {id, Math::Vec3d(animal->getX(), animal->getY(),
                                       animal->getZ())};
            }
        }
        return best;
    };
    dragonHooks_.playerPos = [this]() -> std::optional<Math::Vec3d> {
        if (playerDimension_ != ::world::Dimension::End) return std::nullopt;
        // Spectators are invisible to the dragon's targeting.
        if (networkHandler_ && networkHandler_->gameModeId() == 3)
            return std::nullopt;
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        return Math::Vec3d(playerX_, playerY_, playerZ_);
    };
    dragonHooks_.playerInvulnerable = [this]() -> bool {
        return saveGameMode_ == "creative" || saveGameMode_ == "spectator";
    };
    dragonHooks_.losClear = [this](double x1, double y1, double z1,
                                   double x2, double y2, double z2) -> bool {
        world::ServerWorld* end = ensureWorld(::world::Dimension::End);
        if (!end) return true;
        const double dx = x2 - x1, dy = y2 - y1, dz = z2 - z1;
        const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
        const int steps = std::max(1, static_cast<int>(len / 0.4));
        for (int i = 1; i < steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            const int bx = static_cast<int>(std::floor(x1 + dx * t));
            const int by = static_cast<int>(std::floor(y1 + dy * t));
            const int bz = static_cast<int>(std::floor(z1 + dz * t));
            const auto& def = block::Blocks::fromRawId(end->getBlock(bx, by, bz));
            if (def.solid && !def.fluid) return false;
        }
        return true;
    };
    dragonHooks_.hurtPlayer = [this](float amount) {
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            damagePlayerLocked(amount);
        }
        syncVitalsIfChanged();
    };
    dragonHooks_.spawnFireball = [this](double x, double y, double z,
                                        double vx, double vy, double vz) {
        const int fireballType = entity::EntityTypes::idForIdentifier(
            "minecraft:dragon_fireball");
        if (fireballType < 0) return;
        pendingProjectiles_.push_back(
            PendingProjectile{fireballType, x, y, z, vx, vy, vz,
                              ::world::Dimension::End});
    };
    dragonHooks_.spawnBreathCloud =
        [this](double x, double y, double z, float radius,
               float radiusGrowth, int duration, float damage) -> int {
        return spawnDragonBreathCloud(x, y, z, radius, radiusGrowth,
                                      duration, damage);
    };
    dragonHooks_.removeBreathCloud = [this](int id) {
        removeDragonBreathCloud(id);
    };
    dragonHooks_.mobGriefing = [this]() -> bool {
        return ::server::command::GameRule::getBool("mobGriefing", true);
    };
    return dragonHooks_;
}



int IntegratedServer::spawnDragonBreathCloud(double x, double y, double z,
                                             float radius, float radiusGrowth,
                                             int duration, float damage) {
    // Caller holds animalsMutex_ (brain ticks run inside it).
    DragonBreathCloud cloud;
    cloud.id = nextDragonCloudId_++;
    cloud.x = x; cloud.y = y; cloud.z = z;
    cloud.radius = radius;
    cloud.radiusGrowth = radiusGrowth;
    cloud.duration = duration;
    cloud.damage = damage;
    dragonBreathClouds_.push_back(cloud);
    return cloud.id;
}



void IntegratedServer::removeDragonBreathCloud(int id) {
    for (auto it = dragonBreathClouds_.begin();
         it != dragonBreathClouds_.end(); ++it) {
        if (it->id == id) {
            dragonBreathClouds_.erase(it);
            return;
        }
    }
}



void IntegratedServer::tickDragonBreathClouds() {
    if (dragonBreathClouds_.empty() || playerDimension_ != ::world::Dimension::End)
        return;
    double px = 0.0, py = 0.0, pz = 0.0;
    bool invulnerable = false;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    invulnerable = saveGameMode_ == "creative" || saveGameMode_ == "spectator";
    for (auto it = dragonBreathClouds_.begin();
         it != dragonBreathClouds_.end();) {
        DragonBreathCloud& cloud = *it;
        ++cloud.age;
        if (cloud.age >= cloud.waitTime + cloud.duration) {
            it = dragonBreathClouds_.erase(it);
            continue;
        }
        if (cloud.radiusGrowth != 0.0f) {
            cloud.radius += cloud.radiusGrowth;
            if (cloud.radius < 0.5f) {
                it = dragonBreathClouds_.erase(it);
                continue;
            }
        }
        // Java AreaEffectCloudEntity: effect checks every 5 ticks with a
        // 20-tick per-entity reapplication delay -> damage every 20 ticks
        // while inside the radius (XZ distance only — Java ignores Y).
        // Instant Damage: 0.5 * (6 << amp) -> 3 for amp 0, 6 for amp 1.
        if (!invulnerable && cloud.age >= cloud.waitTime &&
            cloud.age % 20 == 0) {
            const double dx = px - cloud.x;
            const double dz = pz - cloud.z;
            // Java pre-filters by the cloud's bounding box (|dy| <= r),
            // then applies the XZ radius check.
            if (std::abs(py - cloud.y) <= cloud.radius &&
                dx * dx + dz * dz <= static_cast<double>(cloud.radius) * cloud.radius) {
                dragonHooks_.hurtPlayer(cloud.damage);
            }
        }
        ++it;
    }
}



server::EnderDragonBrain& IntegratedServer::dragonMindFor(
    std::int32_t entityId, entity::PassiveAnimalEntity& dragon) {
    auto it = dragonMinds_.find(entityId);
    if (it == dragonMinds_.end()) {
        it = dragonMinds_.emplace(
            entityId,
            std::make_unique<server::EnderDragonBrain>(worldSeed_)).first;
    }
    (void)dragon;
    return *it->second;
}



bool IntegratedServer::damageDragonEntity(
    std::int32_t entityId, entity::PassiveAnimalEntity& dragon,
    float amount, server::EnderDragonBrain::DamageKind kind,
    double hitX, double hitY, double hitZ) {
    auto& brain = dragonMindFor(entityId, dragon);
    return brain.damage(dragon, amount, kind, hitX, hitY, hitZ,
                        dragonHooks());
}



void IntegratedServer::notifyCrystalDestroyed(std::int32_t crystalId,
                                              double x, double y, double z) {
    // Caller holds animalsMutex_ (the dead-entity sweep in
    // advanceAnimalsToNow).
    for (auto& [dragonId, brain] : dragonMinds_) {
        const auto dit = animals_.find(dragonId);
        if (dit == animals_.end() || !dit->second || dit->second->isDead())
            continue;
        brain->crystalDestroyed(*dit->second, crystalId, x, y, z,
                                dragonHooks());
        return;   // single dragon per fight
    }
}



void IntegratedServer::tickEnderDragon(std::int32_t entityId,
                                       entity::PassiveAnimalEntity& dragon) {
    auto& brain = dragonMindFor(entityId, dragon);
    brain.tick(dragon, dragonHooks());
    // Boss bar progress mirrors the dragon's health fraction (Java's
    // bossEvent(BossBar.Color...) updates on damage).
    sendDragonBossBarProgress(dragon.getHealth(), dragon.getMaxHealth());
}



void IntegratedServer::tickBlazeAttack(
    std::int32_t entityId, entity::PassiveAnimalEntity& blaze,
    const entity::ai::AiContext& context) {
    // Java BlazeEntity: every ~2s lobs a small fireball when the player
    // is within ~16 blocks. The projectile itself is a FireballEntity.
    int& cooldown = blazeShootCooldown_[entityId];
    if (cooldown > 0) { --cooldown; return; }
    cooldown = 10;   // re-check soon while out of range
    // Creative/spectator players aren't attack targets.
    if (context.playerAttackable && !context.playerAttackable()) return;
    if (!context.nearestPlayer) return;
    const auto player = context.nearestPlayer();
    if (!player) return;

    const double px = player->x, py = player->y + 1.2, pz = player->z;
    double dx = px - blaze.getX();
    double dy = py - (blaze.getY() + 1.0);
    double dz = pz - blaze.getZ();
    const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (dist > 16.0 || dist < 1.0e-3) return;

    const int fireballType = entity::EntityTypes::idForIdentifier(
        "minecraft:small_fireball");
    if (fireballType < 0) return;

    // Java's fireball has slight random spread.
    static std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<double> spread(-0.04, 0.04);
    dx += spread(rng); dy += spread(rng); dz += spread(rng);
    const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (len < 1.0e-6) return;
    constexpr double speed = 1.0;   // blocks per tick (~20 b/s)

    // Spawn just ahead of the blaze so it doesn't collide with its own hitbox.
    PendingProjectile shot;
    shot.typeId = fireballType;
    shot.x = blaze.getX() + dx / len * 0.9;
    shot.y = blaze.getY() + 1.0 + dy / len * 0.9;
    shot.z = blaze.getZ() + dz / len * 0.9;
    shot.vx = dx / len * speed;
    shot.vy = dy / len * speed;
    shot.vz = dz / len * speed;
    shot.dimension = blaze.getDimension();
    pendingProjectiles_.push_back(shot);
    cooldown = 30 + static_cast<int>(rng() % 30);   // ~1.5-3s like Java
    (void)entityId;
}



bool IntegratedServer::crystalShowBottom(::world::Dimension dimension,
                                         double x, double y, double z) const {
    // The block directly under the crystal's feet: spike crystals sit on
    // the bedrock cap (Java keeps SHOW_BOTTOM=true); anything else —
    // /summon, item placement — does not get the base plate.
    world::ServerWorld* world = nullptr;
    if (dimension == ::world::Dimension::Overworld) world = overworldWorld_.get();
    else if (dimension == ::world::Dimension::Nether) world = netherWorld_.get();
    else if (dimension == ::world::Dimension::End) world = endWorld_.get();
    if (!world) return false;
    return world->getBlock(static_cast<int>(std::floor(x)),
                           static_cast<int>(std::floor(y)) - 1,
                           static_cast<int>(std::floor(z))) ==
           static_cast<std::uint16_t>(block::BlockId::BEDROCK);
}

} // namespace server
