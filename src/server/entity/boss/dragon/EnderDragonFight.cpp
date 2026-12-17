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
#include "network/packet/EntityBeamTargetS2CPacket.h"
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
    // Java worldgen places a crystal on EVERY spike during chunk gen —
    // independent of fight state — so seed the initial population once
    // (crystalsSeeded_ persists; player-killed crystals then stay dead
    // like Java instead of respawning on each End entry).
    if (!crystalsSeeded_) {
        if (crystalType < 0 || crystalsExist) {
            crystalsSeeded_ = true;
        } else {
            spawnMissingEndCrystals();
            crystalsSeeded_ = true;
        }
    }
    if (!dragonFightDataLoaded_) {
        // No fight.dat (fresh or pre-fight world): Java's
        // convertFromLegacy — a portal ring around the bedrock center
        // column means the dragon was killed before (worldContainsEndPortal
        // -> previouslyKilled). The (0,y,0) column stays bedrock, so scan
        // the inner ring cells for end_portal instead.
        const std::uint16_t portalId = static_cast<std::uint16_t>(
            block::Blocks::fromName("minecraft:end_portal").id);
        bool portalFound = false;
        for (int y = 140; y >= 30 && !portalFound; --y) {
            if (end->getBlock(1, y, 0) == portalId ||
                end->getBlock(-1, y, 0) == portalId ||
                end->getBlock(0, y, 1) == portalId ||
                end->getBlock(0, y, -1) == portalId)
                portalFound = true;
        }
        if (portalFound) {
            // Java previouslyKilled persists across sessions: a found
            // portal means the dragon was killed before (first-kill XP
            // stays spent).
            dragonKilledBefore_ = true;
            dragonKilled_ = true;   // Java dragonKilled — respawn eligible
            // Recover endFountainPosY_ — tryRespawnDragon needs the
            // portal level even when the player joins after the kill.
            generateEndFountain(false);
        }
        // Resolved either way — later entries must not re-derive (a
        // removed portal would otherwise resurrect the dragon).
        dragonFightDataLoaded_ = true;
    }
    if (!dragonKilled_) {
        if (!dragonExists) {
            // The fountain structure (bedrock bowl, torches, column) is
            // part of the main island from fight start; only the
            // end_portal cells wait for dragonKilled.
            dragonKilled_ = false;   // fight active — dragon missing
            generateEndFountain(false);
            spawnEnderDragon();
        } else if (!dragonBossBarSent_) {
            // Fight already running (e.g. rejoin): re-add the boss bar
            // like Java's EnderDragonFight re-showing it on fight load.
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
    } else if (endFountainPosY_ <= 0) {
        // Killed state with no recorded portal level: locate the fountain
        // so tryRespawnDragonImpl's crystal checks can run.
        generateEndFountain(false);
    }
}

void IntegratedServer::spawnEnderDragon() {
    const int dragonType = ::entity::EntityTypes::idForIdentifier(
        "minecraft:ender_dragon");
    if (dragonType < 0) return;
    // Java EnderDragonFight.createDragon: getWorldChunk(0,128,0) then
    // refreshPositionAndAngles(0, 128, 0, world.random*360, 0) — the
    // dragon always appears at the fight origin, high above the main
    // island, with a random heading.
    const double spawnY = 128.0;
    static std::mt19937 spawnYawRng(std::random_device{}());
    std::uniform_real_distribution<float> yawDist(0.0f, 360.0f);
    const float spawnYaw = yawDist(spawnYawRng);
    std::int32_t entityId = 0;
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        entityId = 2000000000;
        while (animals_.find(entityId) != animals_.end()) ++entityId;
        auto dragon = std::make_shared<entity::PassiveAnimalEntity>(
            dragonType, entityId, 0.0, spawnY, 0.0);
        dragon->setPosition(0.0, spawnY, 0.0, spawnYaw, 0.0f);
        dragon->setDimension(::world::Dimension::End);
        animals_.emplace(entityId, std::move(dragon));
    }
    // Java EnderDragonEntity.onSummoned -> SUMMONED_ENTITY.trigger.
    {
        std::lock_guard<std::mutex> lock(summonMutex_);
        pendingSummonedEntity_ = "minecraft:ender_dragon";
    }
    // Java EnderDragonFight.showDragon/createDragon -> dragonUuid set:
    // the fight now tracks this dragon.
    dragonKnown_ = true;
    dragonMinds_[entityId] =
        std::make_unique<server::EnderDragonBrain>(worldSeed_);
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            auto packet = std::make_shared<::network::packet::s2c::play::EntitySpawnS2CPacket>();
            packet->id = entityId;
            packet->x = 0.0; packet->y = spawnY; packet->z = 0.0;
            packet->yaw = static_cast<int>(spawnYaw * 256.0f / 360.0f) & 0xFF;
            packet->entityData = dragonType;
            packet->dimension = static_cast<int>(::world::Dimension::End);
            networkHandler_->sendPacket(packet);
        }
    }
    // Java EnderDragonFight.showDragon or bossEvent: the fight's boss bar
    // appears as soon as the dragon spawns, keeping the percent it had
    // (0 after a kill until the first updateFight raises it).
    sendDragonBossBarAdd(dragonBossBarFraction_);
}

void IntegratedServer::spawnMissingEndCrystals() {
    const int crystalType = ::entity::EntityTypes::idForIdentifier(
        "minecraft:ender_crystal");
    if (crystalType < 0) return;
    const auto spikes = ::world::ChunkSerializer::endSpikes(worldSeed_);
    // Skip spikes that already have a living crystal — the respawn
    // sequence only restores destroyed ones.
    auto crystalNear = [&](double cx, double cy, double cz) {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        for (const auto& [id, animal] : animals_) {
            if (!animal || animal->isDead() ||
                animal->getDimension() != ::world::Dimension::End ||
                animal->getTypeId() != crystalType) continue;
            const double dx = animal->getX() - cx;
            const double dy = animal->getY() - cy;
            const double dz = animal->getZ() - cz;
            if (dx * dx + dy * dy + dz * dz < 4.0) return true;
        }
        return false;
    };
    Random crystalYawRand(worldSeed_);
    for (const auto& spike : spikes) {
        const double cx = spike.centerX + 0.5;
        const double cy = spike.height + 1.0;
        const double cz = spike.centerZ + 0.5;
        if (crystalNear(cx, cy, cz)) continue;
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
    // Java ServerBossBar.setDragonMusic(true).setThickenFog(true):
    // flags byte bit1 (dragonMusic) | bit2 (thickenFog).
    packet->flags = 0x06;
    networkHandler_->sendPacket(packet);
    dragonBossBarSent_ = true;
    dragonBossBarHealth_ = packet->health;
}



void IntegratedServer::sendDragonBossBarProgress(float health, float maxHealth) {
    if (!dragonBossBarSent_ || maxHealth <= 0.0f) return;
    const float fraction = std::clamp(health / maxHealth, 0.0f, 1.0f);
    dragonBossBarFraction_ = fraction;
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



// Java EnderDragonFight.updatePlayers: bossBar membership = players in
// the End world within 192 blocks of (0,128,0). Single-player port:
// recompute membership every 20 ticks; ADD on join-in-range, REMOVE on
// leaving The End (or straying out of range).
void IntegratedServer::updateDragonBossBarMembership() {
    bool member = false;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (playerDimension_ == ::world::Dimension::End) {
            const double dx = playerX_;
            const double dy = playerY_ - 128.0;
            const double dz = playerZ_;
            member = dx * dx + dy * dy + dz * dz <= 192.0 * 192.0;
        }
    }
    // Java bossBar.setVisible(!dragonKilled): the bar hides while the
    // exit portal is open and reappears when a respawn sequence ends.
    if (member && !dragonKilled_ && !dragonBossBarSent_) {
        float fraction = dragonBossBarFraction_;
        const int dragonType = ::entity::EntityTypes::idForIdentifier(
            "minecraft:ender_dragon");
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            for (const auto& [id, animal] : animals_) {
                if (animal && !animal->isDead() &&
                    animal->getTypeId() == dragonType &&
                    animal->getDimension() == ::world::Dimension::End &&
                    animal->getMaxHealth() > 0.0f) {
                    fraction = animal->getHealth() / animal->getMaxHealth();
                    break;
                }
            }
        }
        sendDragonBossBarAdd(fraction);
    } else if ((!member || dragonKilled_) && dragonBossBarSent_) {
        sendDragonBossBarRemove();
    }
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
    // Java EndGatewayFeature with createConfig() (empty exit pos): the
    // ring gateway creates its outer-island portal on first use.
    registerEndGateway(gx, gy, gz);
    // Java EnderDragonFight.generateEndGateway -> syncWorldEvent(3000).
    sendWorldEvent(3000, gx, gy, gz, 0, ::world::Dimension::End);
}



const server::DragonFightHooks& IntegratedServer::dragonHooks() {
    if (dragonHooksInit_) return dragonHooks_;
    dragonHooksInit_ = true;
    dragonHooks_.getBlock = [this](int x, int y, int z) -> std::uint16_t {
        world::ServerWorld* end = ensureWorld(::world::Dimension::End);
        return end ? end->getBlock(x, y, z)
                   : static_cast<std::uint16_t>(block::BlockId::AIR);
    };
    dragonHooks_.getBlockLoaded = [this](int x, int y, int z) -> std::uint16_t {
        world::ServerWorld* end = ensureWorld(::world::Dimension::End);
        std::uint16_t out = 0;
        return (end && end->getBlockIfLoaded(x, y, z, out)) ? out : 0;
    };
    dragonHooks_.setBlock = [this](int x, int y, int z,
                                   std::uint16_t id) -> bool {
        world::ServerWorld* end = ensureWorld(::world::Dimension::End);
        if (!end || !end->setBlock(x, y, z, id)) return false;
        sendBlockUpdate(x, y, z, id, ::world::Dimension::End);
        return true;
    };
    dragonHooks_.nodeSurfaceY = [this](int x, int z) -> int {
        // Java getTopPosition(MOTION_BLOCKING_NO_LEAVES).getY() is the
        // topmost solid block's y; endSurfaceY returns the first air
        // cell above it (the raw heightmap value), so subtract one.
        return ::world::ChunkSerializer::endSurfaceY(worldSeed_, x, z) - 1;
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
        // Java EnderDragonFight.getAliveEndCrystals: the cached count of
        // crystals inside spike bounding boxes, refreshed every 100
        // ticks by countAliveCrystals (tickDragonFight).
        return endCrystalsAlive_;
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
    dragonHooks_.hurtPlayer = [this](float amount, double x, double z) {
        float healthDamage = 0.0f;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            healthDamage = damagePlayerLocked(amount, true, true,
                                              PlayerDamageKind::kGeneric,
                                              false, 0.1f);
        }
        syncVitalsIfChanged();
        // Java LivingEntity.damage: landed hits knock the player back
        // away from the damage source (dragon part / breath cloud).
        if (healthDamage > 0.0f) sendPlayerKnockback(x, z);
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
    dragonHooks_.dyingParticle = [this](std::int32_t entityId) {
        sendEntityStatus(entityId, 200);   // client: explosion-emitter burst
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
                dragonHooks_.hurtPlayer(cloud.damage, cloud.x, cloud.z);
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
    double hitX, double hitY, double hitZ,
    server::EnderDragonBrain::HitPart part) {
    auto& brain = dragonMindFor(entityId, dragon);
    return brain.damage(dragon, amount, kind, hitX, hitY, hitZ,
                        dragonHooks(), part);
}



void IntegratedServer::notifyCrystalDestroyed(std::int32_t crystalId,
                                              double x, double y, double z) {
    // Caller holds animalsMutex_ (the dead-entity sweep in
    // advanceAnimalsToNow).
    // Java EnderDragonFight.crystalDestroyed: a spawn-state crystal
    // dying mid-sequence aborts the respawn instead of healing.
    if (dragonSpawnState_ != DragonSpawnState::kNone &&
        std::find(spawnCrystals_.begin(), spawnCrystals_.end(),
                  crystalId) != spawnCrystals_.end()) {
        abortDragonRespawn();
        return;
    }
    // Java EnderDragonFight.crystalDestroyed (non-abort): refresh
    // endCrystalsAlive immediately, then forward to the dragon.
    countAliveCrystals();
    // Java EndCrystalEntity.damage: a non-explosive kill spawned a
    // power-6 DESTROY explosion before crystalDestroyed ran. Ours is
    // flagged on the entity and queued here (the sweep holds
    // animalsMutex_; explodeAt re-locks it, so defer like creeper fuse).
    {
        const auto cit = animals_.find(crystalId);
        if (cit != animals_.end() && cit->second) {
            if (auto* crystal = dynamic_cast<entity::EndCrystalEntity*>(
                    cit->second.get())) {
                if (crystal->deathExplosionPending()) {
                    crystal->clearDeathExplosion();
                    std::lock_guard<std::mutex> lock(explosionQueueMutex_);
                    pendingExplosions_.push_back(
                        {x, y, z, 6.0f, false});
                }
            }
        }
    }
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
    // Java EnderDragonFight.updateFight (driven by the dragon's tick):
    // boss bar progress + dragonSeenTimer reset — a live, ticking dragon
    // never looks "unseen" to checkDragonSeen.
    dragonSeenTimer_ = 0;
    sendDragonBossBarProgress(dragon.getHealth(), dragon.getMaxHealth());
    // The first ADD can be dropped when it is sent during world load,
    // before the client's boss-bar callback is registered (join race);
    // UPDATE_PROGRESS for an unknown uuid is then ignored forever.
    // Resend the ADD every ~5s while the bar is tracked so it always
    // converges (client applyBossBar overwrites the entry).
    if (dragonBossBarSent_ && ++dragonBossBarResendTicks_ >= 100) {
        dragonBossBarResendTicks_ = 0;
        sendDragonBossBarAdd(dragon.getMaxHealth() > 0.0f
            ? dragon.getHealth() / dragon.getMaxHealth() : 1.0f);
    }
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



void IntegratedServer::sendEntityStatus(std::int32_t entityId,
                                        std::uint8_t status) {
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (!networkHandler_) return;
    auto packet = std::make_shared<
        ::network::packet::s2c::play::EntityStatusS2CPacket>();
    packet->entityId = entityId;
    packet->status = status;
    networkHandler_->sendPacket(packet);
}



// Java EnderDragonEntity.updatePostDeath: 200 ticks of corpse animation —
// rise 0.1/tick, spin 20°/tick, XP orbs at the Java cadence (>150 every
// 5th tick worth 8%, plus the final 20% at tick 200), then dragonKilled()
// cleanup and removal. Explosion particles are client-driven off status
// 201 (this function only relays transforms and orbs).
void IntegratedServer::tickDragonDeathAnims() {
    if (dragonDeathAnims_.empty()) return;
    // Java EnderDragonEntity.updatePostDeath gates every XP orb spawn on
    // the doMobLoot gamerule.
    const bool doMobLoot =
        ::server::command::GameRule::getBool("doMobLoot", true);
    struct OrbDrop {
        double x, y, z;
        int xp;
        ::world::Dimension dimension;
    };
    std::vector<OrbDrop> orbDrops;
    std::vector<std::int32_t> finished;
    std::vector<std::shared_ptr<::network::packet::s2c::play::
        EntityPositionS2CPacket>> moves;
    {
        std::lock_guard<std::mutex> animalsLock(animalsMutex_);
        for (auto& [id, anim] : dragonDeathAnims_) {
            auto it = animals_.find(id);
            if (it == animals_.end() || !it->second) {
                finished.push_back(id);
                continue;
            }
            auto& dragon = *it->second;
            ++anim.ticks;
            const int t = anim.ticks;
            dragon.setPosition(dragon.getX(), dragon.getY() + 0.1,
                               dragon.getZ(),
                               dragon.getYaw() + 20.0f, dragon.getPitch());
            if (doMobLoot && t > 150 && (t % 5) == 0) {
                const int xp = static_cast<int>(anim.totalXp * 0.08f);
                if (xp > 0)
                    orbDrops.push_back({dragon.getX(), dragon.getY(),
                                        dragon.getZ(), xp,
                                        dragon.getDimension()});
            }
            // Java updatePostDeath: EXPLOSION_EMITTER particle every tick
            // while deathTime is in [180, 200].
            if (t >= 180 && t <= 200) sendEntityStatus(id, 200);
            if (t >= 200) {
                const int xp = static_cast<int>(anim.totalXp * 0.20f);
                if (doMobLoot && xp > 0)
                    orbDrops.push_back({dragon.getX(), dragon.getY(),
                                        dragon.getZ(), xp,
                                        dragon.getDimension()});
                finished.push_back(id);
            } else {
                // Corpse transform rides EntityPositionS2CPacket like a
                // live fight entity (whole-island range, no chunk cutoff).
                auto packet = std::make_shared<
                    ::network::packet::s2c::play::EntityPositionS2CPacket>();
                packet->id = id;
                packet->x = dragon.getX();
                packet->y = dragon.getY();
                packet->z = dragon.getZ();
                packet->yaw = dragon.getYaw();
                packet->pitch = dragon.getPitch();
                packet->onGround = dragon.isOnGround();
                moves.push_back(std::move(packet));
            }
        }
    }
    for (const auto& drop : orbDrops)
        spawnExperienceOrbs(drop.x, drop.y, drop.z, drop.xp, drop.dimension);
    if (!moves.empty()) {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            for (const auto& packet : moves)
                networkHandler_->sendPacket(packet);
        }
    }
    if (finished.empty()) return;
    std::lock_guard<std::mutex> animalsLock(animalsMutex_);
    for (const std::int32_t id : finished) {
        const auto animIt = dragonDeathAnims_.find(id);
        const bool firstKill =
            animIt != dragonDeathAnims_.end() && animIt->second.firstKill;
        auto it = animals_.find(id);
        if (it != animals_.end() && it->second)
            finalizeDragonKill(id, *it->second, firstKill);
        dragonDeathAnims_.erase(id);
    }
}



// Java EnderDragonFight.dragonKilled + EnderDragonEntity.remove at the end
// of updatePostDeath: boss bar down, exit portal, gateway, first-kill egg,
// then the corpse despawns.
void IntegratedServer::finalizeDragonKill(std::int32_t entityId,
                                          entity::PassiveAnimalEntity& dragon,
                                          bool firstKill) {
    (void)dragon;
    dragonMinds_.erase(entityId);
    // Java EnderDragonFight.dragonKilled: bossEvent ends, exit portal
    // opens, gateway spawns, dragonKilled stays set until a respawn
    // sequence completes (dragonKilled_ gates tryRespawnDragon).
    dragonKilled_ = true;
    sendDragonBossBarRemove();   // EnderDragonFight.bossEvent end
    dragonBossBarFraction_ = 0.0f;   // Java bossBar.setPercent(0.0f)
    generateEndFountain(true);   // EnderDragonFight.dragonKilled
    generateEndGateway();        // -> generateNewEndGateway
    if (firstKill && endFountainPosY_ > 0 && endWorld_) {
        const int eggY = endFountainPosY_ + 4;
        const std::uint16_t eggId = static_cast<std::uint16_t>(
            block::Blocks::fromName("minecraft:dragon_egg").id);
        if (endWorld_->setBlock(0, eggY, 0, eggId))
            sendBlockUpdate(0, eggY, 0, eggId, ::world::Dimension::End);
    }
    animals_.erase(entityId);
    if (networkHandler_) {
        auto despawn = std::make_shared<
            ::network::packet::s2c::play::EntityDespawnS2CPacket>();
        despawn->entityId = entityId;
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(despawn);
    }
}

// Java EnderDragonFight.respawnDragon(): called every fight tick. With
// dragonKilled set, no spawn state running and no dragon alive, four
// End Crystals inside the unit boxes at exitPortal.up(1).offset(dir, 2)
// start the EnderDragonSpawnState sequence: the exit crystals beam to
// the fountain, the ten spikes regenerate one per 40 ticks (beams
// retargeting to each), then the dragon spawns.
void IntegratedServer::tryRespawnDragon() {
    std::lock_guard<std::mutex> lock(animalsMutex_);
    tryRespawnDragonImpl();
}

void IntegratedServer::tryRespawnDragonImpl() {
    // Caller holds animalsMutex_.
    // Java dragonKilled && dragonSpawnState == null gate.
    if (!dragonKilled_ || dragonSpawnState_ != DragonSpawnState::kNone ||
        endFountainPosY_ <= 0) return;
    const int crystalType = ::entity::EntityTypes::idForIdentifier(
        "minecraft:ender_crystal");
    const int dragonType = ::entity::EntityTypes::idForIdentifier(
        "minecraft:ender_dragon");
    if (crystalType < 0) return;
    for (const auto& [id, animal] : animals_) {
        if (animal && !animal->isDead() &&
            animal->getTypeId() == dragonType &&
            animal->getDimension() == ::world::Dimension::End)
            return;   // dragon already alive
    }
    // Java dragonSpawnState == null gate: no respawn while the previous
    // dragon's death sequence is still playing out.
    if (!dragonDeathAnims_.empty()) return;
    // exitPortalLocation = (0, endFountainPosY_, 0); Java checks
    // Box(exitPortal.up(1).offset(dir, 2)) — a unit cube one block above
    // the portal plane, two blocks out cardinally. The 2x2 crystal hitbox
    // placed on the distance-3 bedrock rim intersects it.
    const double checkY = static_cast<double>(endFountainPosY_) + 1.0;
    static const int kDirs[4][2] = {{2, 0}, {-2, 0}, {0, 2}, {0, -2}};
    std::array<bool, 4> sideFound{};
    // Java list.addAll(list2): EVERY crystal inside a check box is
    // consumed by the respawn, not just the first per side.
    std::vector<std::int32_t> matchedIds;
    for (const auto& [id, animal] : animals_) {
        if (!animal || animal->isDead() ||
            animal->getDimension() != ::world::Dimension::End ||
            animal->getTypeId() != crystalType) continue;
        const Math::Box box = animal->getBoundingBox();
        bool matched = false;
        for (int d = 0; d < 4; ++d) {
            const double bx = static_cast<double>(kDirs[d][0] * 2);
            const double bz = static_cast<double>(kDirs[d][1] * 2);
            if (box.x1 < bx + 1.0 && box.x2 > bx &&
                box.y1 < checkY + 1.0 && box.y2 > checkY &&
                box.z1 < bz + 1.0 && box.z2 > bz) {
                sideFound[d] = true;
                matched = true;
            }
        }
        if (matched) matchedIds.push_back(id);
    }
    for (int d = 0; d < 4; ++d)
        if (!sideFound[d]) return;   // missing a side
    // Java respawnDragon(list): the old fountain pattern cells become
    // END_STONE, then generateEndPortal(false) rebuilds the closed
    // fountain — net effect: end_portal cells -> AIR. The matched exit
    // crystals are NOT consumed here: they stay alive beaming through
    // the whole sequence and are exploded away at spawn-state END.
    world::ServerWorld* end = ensureWorld(::world::Dimension::End);
    if (end) {
        const std::uint16_t portalId = static_cast<std::uint16_t>(
            block::Blocks::fromName("minecraft:end_portal").id);
        const std::uint16_t airId = static_cast<std::uint16_t>(block::BlockId::AIR);
        std::vector<std::array<int, 3>> updates;
        for (int bz = -2; bz <= 2; ++bz) {
            for (int bx = -2; bx <= 2; ++bx) {
                if (bx * bx + bz * bz > 6) continue;
                if (bx == 0 && bz == 0) continue;
                if (end->getBlock(bx, endFountainPosY_, bz) != portalId)
                    continue;
                if (!end->setBlock(bx, endFountainPosY_, bz, airId)) continue;
                updates.push_back({bx, endFountainPosY_, bz});
            }
        }
        for (const auto& u : updates)
            sendBlockUpdate(u[0], u[1], u[2], airId, ::world::Dimension::End);
    }
    // EnderDragonSpawnState.START — the sequence's first tick beams the
    // exit crystals to (0,128,0) and advances to PREPARING.
    dragonSpawnState_ = DragonSpawnState::kStart;
    spawnStateTimer_ = 0;
    spawnCrystals_ = matchedIds;
}



// Java EndCrystalEntity.setBeamTarget + BEAM_TARGET tracked data.
// Caller holds animalsMutex_ (spawn-state ticks run inside it).
void IntegratedServer::sendCrystalBeamTarget(std::int32_t entityId, bool has,
                                             int x, int y, int z) {
    {
        const auto it = animals_.find(entityId);
        if (it != animals_.end() && it->second) {
            if (auto* crystal = dynamic_cast<entity::EndCrystalEntity*>(
                    it->second.get())) {
                if (has) crystal->setBeamTarget(x, y, z);
                else crystal->clearBeamTarget();
            }
        }
    }
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (!networkHandler_) return;
    auto packet = std::make_shared<
        ::network::packet::s2c::play::EntityBeamTargetS2CPacket>();
    packet->entityId = entityId;
    packet->has = has;
    packet->x = x; packet->y = y; packet->z = z;
    networkHandler_->sendPacket(packet);
}



// Java EnderDragonFight.resetEndCrystals: every crystal inside a spike's
// bounding box (cx+-r, 0..256, cz+-r) becomes vulnerable again with no
// beam target. Caller holds animalsMutex_.
void IntegratedServer::resetEndCrystals() {
    const int crystalType = ::entity::EntityTypes::idForIdentifier(
        "minecraft:ender_crystal");
    if (crystalType < 0) return;
    const auto spikes = ::world::ChunkSerializer::endSpikes(worldSeed_);
    for (const auto& [id, animal] : animals_) {
        if (!animal || animal->isDead() ||
            animal->getDimension() != ::world::Dimension::End ||
            animal->getTypeId() != crystalType) continue;
        const double ax = animal->getX(), ay = animal->getY(),
                     az = animal->getZ();
        for (const auto& spike : spikes) {
            if (ax < spike.centerX - spike.radius ||
                ax > spike.centerX + spike.radius ||
                az < spike.centerZ - spike.radius ||
                az > spike.centerZ + spike.radius) continue;
            if (auto* crystal = dynamic_cast<entity::EndCrystalEntity*>(
                    animal.get())) {
                crystal->setInvulnerable(false);
                crystal->clearBeamTarget();
                sendCrystalBeamTarget(id, false, 0, 0, 0);
            }
            break;
        }
    }
}



// Java EnderDragonFight.crystalDestroyed abort branch: a spawn-state
// crystal dying mid-sequence resets the state, restores crystal
// vulnerability and re-opens the exit portal. Caller holds
// animalsMutex_ (notifyCrystalDestroyed runs inside the dead sweep).
void IntegratedServer::abortDragonRespawn() {
    dragonSpawnState_ = DragonSpawnState::kNone;
    spawnStateTimer_ = 0;
    spawnCrystals_.clear();
    resetEndCrystals();
    generateEndFountain(true);   // Java generateEndPortal(true)
}



// Java EndSpikeFeature.generateSpike as invoked by
// EnderDragonSpawnState.SUMMONING_PILLARS with
// EndSpikeFeatureConfig(crystalInvulnerable=true, [spike],
// (0,128,0)): the 21^3 box around the pillar is cleared, a power-5
// DESTROY explosion runs, then the pillar + guarded cage + bedrock cap
// are rebuilt and a fresh invulnerable crystal beams to the fountain.
// Caller holds animalsMutex_; the explosion is queued like creeper
// blasts (explodeAt re-locks animalsMutex_ internally).
void IntegratedServer::regenerateEndSpike(int centerX, int centerZ,
                                          int radius, int height,
                                          bool guarded) {
    world::ServerWorld* end = ensureWorld(::world::Dimension::End);
    if (!end) return;
    const std::uint16_t obsidian = static_cast<std::uint16_t>(
        block::Blocks::fromName("minecraft:obsidian").id);
    const std::uint16_t bedrock = static_cast<std::uint16_t>(block::BlockId::BEDROCK);
    const std::uint16_t air = static_cast<std::uint16_t>(block::BlockId::AIR);
    const std::uint16_t ironBarsBase = static_cast<std::uint16_t>(
        block::Blocks::fromName("minecraft:iron_bars").id);
    (void)ironBarsBase;

    std::vector<std::array<int, 3>> updates;
    auto setCell = [&](int x, int y, int z, std::uint16_t id) {
        if (end->getBlock(x, y, z) == id) return;
        if (!end->setBlock(x, y, z, id)) return;
        updates.push_back({x, y, z});
    };

    // world.removeBlock over the 21^3 box (Java iterates
    // center+-10, height-10..height+10).
    for (int bz = centerZ - 10; bz <= centerZ + 10; ++bz)
        for (int bx = centerX - 10; bx <= centerX + 10; ++bx)
            for (int by = height - 10; by <= height + 10; ++by)
                if (end->getBlock(bx, by, bz) != air)
                    setCell(bx, by, bz, air);

    // Java world.createExplosion(null, cx+0.5, height, cz+0.5, 5.0,
    // DESTROY) — queued for the animal loop's post-sweep drain.
    {
        std::lock_guard<std::mutex> lock(explosionQueueMutex_);
        pendingExplosions_.push_back(
            {centerX + 0.5, static_cast<double>(height), centerZ + 0.5, 5.0f});
    }

    // Java generateSpike: obsidian where dx^2+dz^2 <= r^2+1 && y < height
    // (dy is always 0 — the distance center sits at the block's own Y),
    // air for every other cell above y=65, untouched below.
    const int r2 = radius * radius + 1;
    for (int bz = centerZ - radius; bz <= centerZ + radius; ++bz) {
        for (int bx = centerX - radius; bx <= centerX + radius; ++bx) {
            const int dx = bx - centerX;
            const int dz = bz - centerZ;
            const bool inside = dx * dx + dz * dz <= r2;
            for (int by = 0; by <= height + 10; ++by) {
                if (inside && by < height) setCell(bx, by, bz, obsidian);
                else if (by > 65) setCell(bx, by, bz, air);
            }
        }
    }
    if (guarded) {
        // Java guarded cage: iron bars at height..height+3 over the
        // 5x5 rim (same pattern as the worldgen pass).
        auto barsId = [&](bool n, bool e, bool s, bool w) -> std::uint16_t {
            return static_cast<std::uint16_t>(block::Blocks::stateId(
                "minecraft:iron_bars",
                {{"north", n ? "true" : "false"},
                 {"east", e ? "true" : "false"},
                 {"south", s ? "true" : "false"},
                 {"west", w ? "true" : "false"}}));
        };
        for (int m = -2; m <= 2; ++m)
            for (int n = -2; n <= 2; ++n)
                for (int o = 0; o <= 3; ++o) {
                    const bool bEdge = std::abs(m) == 2;
                    const bool bEdge2 = std::abs(n) == 2;
                    const bool bTop = o == 3;
                    if (!bEdge && !bEdge2 && !bTop) continue;
                    const bool bH = m == -2 || m == 2 || bTop;
                    const bool bV = n == -2 || n == 2 || bTop;
                    setCell(centerX + m, height + o, centerZ + n,
                            barsId(bH && n != -2, bV && m != 2,
                                   bH && n != 2,  bV && m != -2));
                }
    }
    setCell(centerX, height, centerZ, bedrock);
    for (const auto& u : updates)
        sendBlockUpdate(u[0], u[1], u[2], end->getBlock(u[0], u[1], u[2]),
                        ::world::Dimension::End);

    // Java EndSpikeFeature: END_CRYSTAL at (cx+0.5, height+1, cz+0.5),
    // invulnerable, beamTarget=(0,128,0), random yaw.
    const int crystalType = ::entity::EntityTypes::idForIdentifier(
        "minecraft:ender_crystal");
    if (crystalType < 0) return;
    const double cx = centerX + 0.5, cy = height + 1.0, cz = centerZ + 0.5;
    std::int32_t crystalId = 0;
    {
        crystalId = 2000000000;
        while (animals_.find(crystalId) != animals_.end()) ++crystalId;
        static std::mt19937 yawRng(std::random_device{}());
        std::uniform_real_distribution<float> yawDist(0.0f, 360.0f);
        const float yaw = yawDist(yawRng);
        auto crystal = std::make_shared<entity::EndCrystalEntity>(
            crystalType, crystalId, cx, cy, cz);
        crystal->setShowBottom(crystalShowBottom(
            ::world::Dimension::End, cx, cy, cz));
        crystal->setInvulnerable(true);
        crystal->setBeamTarget(0, 128, 0);
        crystal->setDimension(::world::Dimension::End);
        crystal->setPosition(cx, cy, cz, yaw, 0.0f);
        animals_.emplace(crystalId, std::move(crystal));
    }
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            auto packet = std::make_shared<
                ::network::packet::s2c::play::EntitySpawnS2CPacket>();
            packet->id = crystalId;
            packet->x = cx; packet->y = cy; packet->z = cz;
            packet->entityData = crystalType;
            packet->dimension = static_cast<int>(::world::Dimension::End);
            packet->showBottom = crystalShowBottom(
                ::world::Dimension::End, cx, cy, cz);
            networkHandler_->sendPacket(packet);
        }
    }
    sendCrystalBeamTarget(crystalId, true, 0, 128, 0);
}



// One tick of Java's EnderDragonSpawnState enum. Caller holds
// animalsMutex_ (tickDragonFight runs it inside the lock).
void IntegratedServer::tickDragonSpawnState() {
    const int i = spawnStateTimer_++;
    auto beamAll = [&](bool has, int x, int y, int z) {
        for (const std::int32_t id : spawnCrystals_)
            sendCrystalBeamTarget(id, has, x, y, z);
    };
    switch (dragonSpawnState_) {
    case DragonSpawnState::kStart:
        // START: every exit crystal beams to the fountain origin.
        beamAll(true, 0, 128, 0);
        dragonSpawnState_ = DragonSpawnState::kPreparingPillars;
        spawnStateTimer_ = 0;
        break;
    case DragonSpawnState::kPreparingPillars:
        // PREPARING_TO_SUMMON_PILLARS: 100 ticks of 3001 world events.
        if (i < 100) {
            if (i == 0 || i == 50 || i == 51 || i == 52 || i >= 95)
                sendWorldEvent(3001, 0, 128, 0, 0,
                               ::world::Dimension::End);
        } else {
            dragonSpawnState_ = DragonSpawnState::kSummoningPillars;
            spawnStateTimer_ = 0;
        }
        break;
    case DragonSpawnState::kSummoningPillars: {
        // SUMMONING_PILLARS: one spike every 40 ticks — beams retarget
        // on the first tick of each block, the pillar regenerates on
        // the last.
        const bool bl = i % 40 == 0;
        const bool bl2 = i % 40 == 39;
        if (bl || bl2) {
            const int k = i / 40;
            const auto spikes = ::world::ChunkSerializer::endSpikes(worldSeed_);
            if (k < static_cast<int>(spikes.size())) {
                const auto& spike = spikes[static_cast<std::size_t>(k)];
                if (bl) {
                    beamAll(true, spike.centerX,
                            spike.height + 1, spike.centerZ);
                } else {
                    regenerateEndSpike(spike.centerX, spike.centerZ,
                                       spike.radius, spike.height,
                                       spike.guarded);
                }
            } else if (bl) {
                dragonSpawnState_ = DragonSpawnState::kSummoningDragon;
                spawnStateTimer_ = 0;
            }
        }
        break;
    }
    case DragonSpawnState::kSummoningDragon:
        if (i >= 100) {
            // Java setSpawnState(END): dragonKilled=false, createDragon,
            // resetEndCrystals, then each exit crystal loses its beam,
            // pops (power-6 NONE explosion) and is removed.
            dragonSpawnState_ = DragonSpawnState::kNone;
            spawnStateTimer_ = 0;
            dragonKilled_ = false;
            pendingEnderDragonSpawn_ = true;
            resetEndCrystals();
            const std::vector<std::int32_t> exiting = spawnCrystals_;
            spawnCrystals_.clear();
            for (const std::int32_t id : exiting) {
                const auto it = animals_.find(id);
                if (it == animals_.end() || !it->second) continue;
                const double x = it->second->getX();
                const double y = it->second->getY();
                const double z = it->second->getZ();
                sendCrystalBeamTarget(id, false, 0, 0, 0);
                // Java createExplosion(crystal, ..., 6.0, NONE) —
                // deferred like the pillar blasts (explodeNoBlocks
                // re-locks animalsMutex_ internally).
                {
                    std::lock_guard<std::mutex> lock(explosionQueueMutex_);
                    pendingExplosions_.push_back({x, y, z, 6.0f, true});
                }
                animals_.erase(it);
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                if (networkHandler_) {
                    auto despawn = std::make_shared<
                        ::network::packet::s2c::play::EntityDespawnS2CPacket>();
                    despawn->entityId = id;
                    networkHandler_->sendPacket(despawn);
                }
            }
        } else if (i >= 80) {
            sendWorldEvent(3001, 0, 128, 0, 0, ::world::Dimension::End);
        } else if (i == 0) {
            beamAll(true, 0, 128, 0);
        } else if (i < 5) {
            sendWorldEvent(3001, 0, 128, 0, 0, ::world::Dimension::End);
        }
        break;
    case DragonSpawnState::kEnd:
    case DragonSpawnState::kNone:
        break;
    }
}



// Java EnderDragonFight.checkDragonSeen: no alive dragon -> createDragon.
// spawnEnderDragon self-locks animalsMutex_, so the check only sets the
// deferred flag; the animal loop drains it after releasing the lock.
// Caller holds animalsMutex_.
void IntegratedServer::checkDragonSeen() {
    const int dragonType = ::entity::EntityTypes::idForIdentifier(
        "minecraft:ender_dragon");
    if (dragonType < 0) return;
    for (const auto& [id, animal] : animals_) {
        (void)id;
        if (animal && !animal->isDead() &&
            animal->getTypeId() == dragonType &&
            animal->getDimension() == ::world::Dimension::End) {
            // Java: dragonUuid = found.getUuid() — the fight now knows
            // its dragon, dropping checkDragonSeen to the 1200 cadence.
            dragonKnown_ = true;
            return;
        }
    }
    // Java createDragon sets dragonUuid synchronously; ours defers the
    // spawn one loop iteration but the uuid-equivalent is settled now.
    dragonKnown_ = true;
    pendingEnderDragonSpawn_ = true;
}



// Java EnderDragonFight.countAliveCrystals: crystals inside spike
// bounding boxes (cx+-r, 0..256, cz+-r) feed getAliveEndCrystals —
// the brain's inner-ring-only check. Caller holds animalsMutex_.
void IntegratedServer::countAliveCrystals() {
    const int crystalType = ::entity::EntityTypes::idForIdentifier(
        "minecraft:ender_crystal");
    int count = 0;
    if (crystalType >= 0) {
        const auto spikes = ::world::ChunkSerializer::endSpikes(worldSeed_);
        for (const auto& [id, animal] : animals_) {
            (void)id;
            if (!animal || animal->isDead() ||
                animal->getDimension() != ::world::Dimension::End ||
                animal->getTypeId() != crystalType) continue;
            const double ax = animal->getX(), ay = animal->getY(),
                         az = animal->getZ();
            for (const auto& spike : spikes) {
                if (ax >= spike.centerX - spike.radius &&
                    ax <= spike.centerX + spike.radius &&
                    ay >= 0.0 && ay <= 256.0 &&
                    az >= spike.centerZ - spike.radius &&
                    az <= spike.centerZ + spike.radius) {
                    ++count;
                    break;
                }
            }
        }
    }
    endCrystalsAlive_ = count;
}



// Java EnderDragonFight.tick, driven once per animal-loop iteration
// (50 ms). Self-accumulates like advanceAnimalsToNow so the fight keeps
// one tick per 50 ms even when the loop runs late.
void IntegratedServer::tickDragonFight() {
    const auto now = std::chrono::steady_clock::now();
    if (dragonFightLastTickTime_ == std::chrono::steady_clock::time_point{}) {
        dragonFightLastTickTime_ = now;
        return;
    }
    dragonFightRemainder_ += now - dragonFightLastTickTime_;
    dragonFightLastTickTime_ = now;
    constexpr auto tickPeriod = std::chrono::milliseconds(50);
    int ticks = 0;
    while (dragonFightRemainder_ >= tickPeriod && ticks < 20) {
        dragonFightRemainder_ -= tickPeriod;
        ++ticks;
    }
    for (int i = 0; i < ticks; ++i) tickDragonFightOnce();
}

// One Java EnderDragonFight.tick. Everything is gated on boss-bar
// membership — a player in The End within 192 blocks of (0,128,0) — like
// Java's bossBar.getPlayers().isEmpty() check.
void IntegratedServer::tickDragonFightOnce() {
    // updatePlayers every 20 ticks (boss bar add/remove on range).
    if (++dragonBossBarPlayerTimer_ >= 20) {
        dragonBossBarPlayerTimer_ = 0;
        updateDragonBossBarMembership();
    }
    bool member = false;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (playerDimension_ == ::world::Dimension::End) {
            const double dx = playerX_;
            const double dy = playerY_ - 128.0;
            const double dz = playerZ_;
            member = dx * dx + dy * dy + dz * dz <= 192.0 * 192.0;
        }
    }
    if (!member) return;
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        if (dragonSpawnState_ != DragonSpawnState::kNone)
            tickDragonSpawnState();
        if (!dragonKilled_) {
            // Java: dragonUuid == null -> check EVERY tick (fresh world /
            // dragon missing); once known, every 1200 ticks.
            if (!dragonKnown_ || ++dragonSeenTimer_ >= 1200) {
                dragonSeenTimer_ = 0;
                checkDragonSeen();
            }
            if (++crystalCountTimer_ >= 100) {
                crystalCountTimer_ = 0;
                countAliveCrystals();
            }
        }
        tryRespawnDragonImpl();   // Java respawnDragon() validation
    }
    if (pendingEnderDragonSpawn_) {
        pendingEnderDragonSpawn_ = false;
        spawnEnderDragon();
    }
}

} // namespace server
