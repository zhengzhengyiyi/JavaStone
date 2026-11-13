#include "server/IntegratedServer.h"
#include "entity/EntityType.h"
#include "item/Item.h"
#include "util/Logger.h"
#include "server/command/LocateCommand.h"
#include "network/PacketByteBuf.h"
#include "network/packet/ChunkDataS2CPacket.h"
#include "network/packet/BlockUpdateS2CPacket.h"
#include "network/packet/EntityDamageS2CPacket.h"
#include "network/packet/EntityDespawnS2CPacket.h"
#include "network/packet/ContainerSlotUpdateS2CPacket.h"
#include "network/packet/SpawnEntityS2CPacket.h"
#include "network/packet/TeleportEntityS2CPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/PlayerInteractItemC2SPacket.h"
#include "network/packet/UpdateHealthS2CPacket.h"
#include "network/packet/DroppedItemSpawnS2CPacket.h"
#include "network/packet/DimensionChangeS2CPacket.h"
#include "network/packet/BossBarS2CPacket.h"
#include "world/LootTables.h"
#include "world/structure/StructureBootstrap.h"
#include "world/structure/StructureManager.h"
#include "world/gen/BiomeRegistry.h"
#include "server/command/GameRule.h"
#include "block/Blocks.h"
#include "util/Random.h"
#include "util/math/BlockPos.h"
#include "world/WorldSaveHandler.h"
#include "inventory/ItemRegistry.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <limits>
#include <random>
#include <chrono>
#include <iostream>
#include <utility>
#include <vector>

using namespace ::network::packet::s2c::play;

namespace server {

IntegratedServer::IntegratedServer() {
    networkHandler_ = std::make_shared<network::ServerPlayNetworkHandler>(
        [this](const ::network::Packet& packet) {
            // Send packet to client via bridge
            // This will be set in connectToNetwork
        }
    );
}

IntegratedServer::~IntegratedServer() {
    animalThreadRunning_ = false;
    if (animalThread_.joinable()) animalThread_.join();
    overworldChunkManager_.reset();
    netherChunkManager_.reset();
    endChunkManager_.reset();
    overworldWorld_.reset();
    netherWorld_.reset();
    endWorld_.reset();
    serverWorld_ = nullptr;
    chunkManager_ = nullptr;
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        autosaveRunning_ = false;
    }
    autosaveCondition_.notify_all();
    if (autosaveThread_.joinable()) autosaveThread_.join();
    saveBasicData();
}

void IntegratedServer::initialize(std::int64_t worldSeed,
                                   std::function<const ::world::gen::BiomeDefinition&(int, int)> biomeLookup) {
    // Register all structure pools/registry entries up front, single-threaded,
    // so parallel chunk-gen workers only ever read them.
    ::world::structure::StructureBootstrap::initialize();
    worldSeed_ = worldSeed;
    biomeLookup_ = std::move(biomeLookup);
    playerDimension_ = ::world::Dimension::Overworld;
    ensureWorld(::world::Dimension::Overworld);
    serverWorld_ = overworldWorld_.get();
    chunkManager_ = overworldChunkManager_.get();

    // Animals tick on their own 20 TPS thread so they keep moving even when
    // the player is idle (previously they only advanced on player packets).
    animalThreadRunning_ = true;
    animalThread_ = std::thread([this]() { animalLoop(); });
}

void IntegratedServer::configureChunkManager(world::ServerWorld* world,
                                             world::ServerChunkManager* manager,
                                             ::world::Dimension dimension) {
    manager->setChunkDataCallback([this, world, dimension](int chunkX, int chunkZ,
                                                 const std::vector<std::uint16_t>& blocks,
                                                 const std::vector<std::uint8_t>& biomes,
                                                 bool chunkWasCached) {
        std::vector<std::uint16_t> chunkBlocks = blocks;
        std::vector<std::uint8_t> chunkBiomes = biomes;
        // Only consult disk for chunks the world just generated; cached chunks
        // may hold unsaved player edits that disk does not know about yet.
        if (!chunkWasCached && saveHandler_) {
            ::network::WorldSnapshot savedChunk;
            savedChunk.originX = chunkX * 16;
            savedChunk.originZ = chunkZ * 16;
            savedChunk.minY = 0;
            savedChunk.width = 16;
            savedChunk.depth = 16;
            savedChunk.height = 256;
            savedChunk.blocks.assign(16u * 16u * 256u, 0);
            savedChunk.biomes.assign(16u * 16u, 0);
            savedChunk.loadedChunks = {1};
            if (saveHandler_->loadChunk(savedChunk, chunkX, chunkZ, dimension)) {
                chunkBlocks = savedChunk.blocks;
                chunkBiomes = savedChunk.biomes;
                world->setChunkData(chunkX, chunkZ, chunkBlocks, chunkBiomes);
            }
        }
        // Natural spawning is per-dimension like Java's biome spawn
        // entries: passive animals in the Overworld, monsters in the Nether.
        std::vector<entity::PassiveAnimalSpawn> mobSpawns;
        if (::server::command::GameRule::getBool("doMobSpawning", true)) {
            if (dimension == ::world::Dimension::Overworld) {
                mobSpawns = entity::generatePassiveAnimalSpawns(
                    worldSeed_, chunkX, chunkZ, chunkBlocks);
            } else if (dimension == ::world::Dimension::Nether) {
                mobSpawns = entity::generateNetherMobSpawns(
                    worldSeed_, chunkX, chunkZ, chunkBlocks);
            }
        }
        for (const auto& spawn : mobSpawns) {
            {
                std::lock_guard<std::mutex> lock(animalsMutex_);
                if (animals_.find(spawn.entityId) == animals_.end()) {
                    auto animal = std::make_shared<entity::PassiveAnimalEntity>(
                        spawn.typeId, spawn.entityId, spawn.x, spawn.y, spawn.z);
                    animal->setDimension(dimension);
                    animals_.emplace(spawn.entityId, std::move(animal));
                }
            }
            // Authoritative spawn: sent for every generated spawn (not just new
            // ones) so the client re-learns animals it culled when chunks left
            // view. The client dedupes by entity ID.
            auto spawnPacket = std::make_shared<::network::packet::s2c::play::EntitySpawnS2CPacket>();
            spawnPacket->id = spawn.entityId;
            spawnPacket->x = spawn.x;
            spawnPacket->y = spawn.y;
            spawnPacket->z = spawn.z;
            spawnPacket->entityData = spawn.typeId;
            spawnPacket->dimension = static_cast<int>(dimension);
            {
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                if (networkHandler_) networkHandler_->sendPacket(spawnPacket);
            }
        }
        auto chunkPacket = std::make_shared<ChunkDataS2CPacket>();
        chunkPacket->chunkX = chunkX;
        chunkPacket->chunkZ = chunkZ;
        chunkPacket->blocks = std::move(chunkBlocks);
        chunkPacket->biomes = std::move(chunkBiomes);
        chunkPacket->isFullChunk = true;
        chunkPacket->dimension = static_cast<int>(dimension);
        {
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) {
                networkHandler_->sendPacket(chunkPacket);
            } else {
                // Generated before the client handler attached (join race):
                // sentChunks_ already marks this "sent" so it would never be
                // resent — the classic ghost-chunk hole. connectToNetwork's
                // clearSentChunks+resend covers it, but log so it's visible.
                ++chunksDroppedNoHandler_;
                ::util::Logger::warn("ChunkNet",
                    "chunk " + std::to_string(chunkX) + "," + std::to_string(chunkZ) +
                    " dim=" + std::to_string(chunkPacket->dimension) +
                    " generated with no network handler — relies on resend");
            }
        }
        if (std::getenv("JS_CHUNK_DEBUG")) {
            ::util::Logger::debug("ChunkNet",
                "S2C send dim=" + std::to_string(chunkPacket->dimension) +
                " chunk=" + std::to_string(chunkX) + "," + std::to_string(chunkZ) +
                " cached=" + (chunkWasCached ? "1" : "0"));
        }
    });
}

world::ServerWorld* IntegratedServer::worldFor(::world::Dimension dimension) {
    return ensureWorld(dimension);
}

world::ServerWorld* IntegratedServer::ensureWorld(::world::Dimension dimension) {
    std::lock_guard<std::mutex> lock(worldsMutex_);
    if (dimension == ::world::Dimension::Nether) {
        if (!netherWorld_) {
            netherWorld_ = std::make_unique<world::ServerWorld>(worldSeed_, dimension);
            netherWorld_->setDiskChunkLoader(
                [this, dimension](int chunkX, int chunkZ,
                                  std::vector<std::uint16_t>& blocks,
                                  std::vector<std::uint8_t>& biomes) {
                    return loadChunkFromDisk(chunkX, chunkZ, blocks, biomes, dimension);
                });
            netherChunkManager_ =
                std::make_unique<world::ServerChunkManager>(netherWorld_.get());
            configureChunkManager(netherWorld_.get(), netherChunkManager_.get(), dimension);
        }
        return netherWorld_.get();
    }
    if (dimension == ::world::Dimension::End) {
        if (!endWorld_) {
            endWorld_ = std::make_unique<world::ServerWorld>(worldSeed_, dimension);
            endWorld_->setDiskChunkLoader(
                [this, dimension](int chunkX, int chunkZ,
                                  std::vector<std::uint16_t>& blocks,
                                  std::vector<std::uint8_t>& biomes) {
                    return loadChunkFromDisk(chunkX, chunkZ, blocks, biomes, dimension);
                });
            endChunkManager_ =
                std::make_unique<world::ServerChunkManager>(endWorld_.get());
            configureChunkManager(endWorld_.get(), endChunkManager_.get(), dimension);
        }
        return endWorld_.get();
    }
    if (!overworldWorld_) {
        overworldWorld_ =
            std::make_unique<world::ServerWorld>(worldSeed_, ::world::Dimension::Overworld);
        overworldWorld_->setDiskChunkLoader(
            [this](int chunkX, int chunkZ,
                   std::vector<std::uint16_t>& blocks,
                   std::vector<std::uint8_t>& biomes) {
                return loadChunkFromDisk(chunkX, chunkZ, blocks, biomes,
                                         ::world::Dimension::Overworld);
            });
        overworldChunkManager_ =
            std::make_unique<world::ServerChunkManager>(overworldWorld_.get());
        configureChunkManager(overworldWorld_.get(), overworldChunkManager_.get(),
                              ::world::Dimension::Overworld);
    }
    return overworldWorld_.get();
}

bool IntegratedServer::loadChunkFromDisk(int chunkX, int chunkZ,
        std::vector<std::uint16_t>& blocks, std::vector<std::uint8_t>& biomes,
        ::world::Dimension dimension) {
    if (!saveHandler_) return false;
    ::network::WorldSnapshot savedChunk;
    savedChunk.originX = chunkX * 16;
    savedChunk.originZ = chunkZ * 16;
    savedChunk.minY = 0;
    savedChunk.width = 16;
    savedChunk.depth = 16;
    savedChunk.height = 256;
    savedChunk.blocks.assign(16u * 16u * 256u, 0);
    savedChunk.biomes.assign(16u * 16u, 0);
    savedChunk.loadedChunks = {1};
    if (!saveHandler_->loadChunk(savedChunk, chunkX, chunkZ, dimension)) return false;
    blocks = std::move(savedChunk.blocks);
    biomes = std::move(savedChunk.biomes);
    return true;
}

world::ServerChunkManager* IntegratedServer::chunkManagerFor(::world::Dimension dimension) {
    if (dimension == ::world::Dimension::Nether) {
        ensureWorld(dimension);
        return netherChunkManager_.get();
    }
    if (dimension == ::world::Dimension::End) {
        ensureWorld(dimension);
        return endChunkManager_.get();
    }
    ensureWorld(::world::Dimension::Overworld);
    return overworldChunkManager_.get();
}

void IntegratedServer::setActiveDimension(::world::Dimension dimension) {
    playerDimension_ = dimension;
    serverWorld_ = worldFor(dimension);
    chunkManager_ = chunkManagerFor(dimension);
    // The client dropped its world snapshot on the dimension change, so
    // every chunk in view must stream again even if this manager already
    // "sent" them (e.g. warmup-generated or from a previous visit).
    chunkManager_->clearSentChunks();
    // Stream the destination dimension's chunks around the player right away
    // (Java sends a fresh chunk batch on dimension change).
    double x = 0.0, z = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        x = playerX_;
        z = playerZ_;
    }
    requestChunksAroundPlayer(x, z, lastViewDistance_);
    lastStreamChunkX_ = static_cast<int>(std::floor(x / 16.0));
    lastStreamChunkZ_ = static_cast<int>(std::floor(z / 16.0));
    resendEntitiesForDimension(dimension);
}

namespace {
bool isNetherPortalBlock(std::uint16_t blockId) {
    return block::Blocks::fromRawId(blockId).name == "minecraft:nether_portal";
}

bool isEndPortalBlock(std::uint16_t blockId) {
    return block::Blocks::fromRawId(blockId).name == "minecraft:end_portal";
}
} // namespace

void IntegratedServer::tickPortalTravel() {
    // Java Entity.updateInPortal / baseTick portal check, run once per
    // server tick. Standing inside a lit portal starts the travel cooldown.
    if (portalCooldownTicks_ > 0) {
        --portalCooldownTicks_;
    }
    if (!serverWorld_) return;
    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        py = playerY_;
        pz = playerZ_;
    }
    const int bx = static_cast<int>(std::floor(px));
    const int by = static_cast<int>(std::floor(py));
    const int bz = static_cast<int>(std::floor(pz));
    // Check the feet and head cells like Java's entity bounding-box portal
    // test (the portal interior is 2x3, so one of these always overlaps).
    // End portals take priority if somehow both overlap.
    const bool insideEnd =
        isEndPortalBlock(serverWorld_->getBlock(bx, by, bz)) ||
        isEndPortalBlock(serverWorld_->getBlock(bx, by + 1, bz));
    const bool inside = insideEnd ||
        isNetherPortalBlock(serverWorld_->getBlock(bx, by, bz)) ||
        isNetherPortalBlock(serverWorld_->getBlock(bx, by + 1, bz));
    if (!inside) {
        portalStanding_ = false;
        portalTravelDelayTicks_ = 0;
        portalEntryDuringCooldown_ = false;
        portalTravelIsEnd_ = false;
        return;
    }
    portalTravelIsEnd_ = insideEnd;
    // Edge-triggered like a door: travel only when the player enters the
    // portal volume. Java re-travels on a timer while standing inside,
    // which ping-pongs the player between dimensions every cooldown; with
    // full world swaps that costs a whole chunk stream each time.
    if (portalStanding_) {
        // A crossing is already queued: count down, then execute. If the
        // player stepped out mid-delay the !inside branch above cancelled it.
        if (portalTravelDelayTicks_ > 0 && --portalTravelDelayTicks_ == 0) {
            const ::world::Dimension before = playerDimension_;
            travelThroughPortal();
            if (playerDimension_ == before) {
                // Travel failed (e.g. no floor for a portal frame): let the
                // player retry instead of leaving them stuck inside.
                portalStanding_ = false;
                portalCooldownTicks_ = 40;
            }
        } else if (portalTravelDelayTicks_ == 0 && portalCooldownTicks_ == 0 &&
                   portalEntryDuringCooldown_) {
            // The player walked in during the cooldown: fire the crossing
            // now that it has expired instead of requiring a re-entry.
            portalEntryDuringCooldown_ = false;
            beginPortalTravel();
        }
        return;
    }
    portalStanding_ = true;
    if (portalCooldownTicks_ > 0) {
        portalEntryDuringCooldown_ = true;
        return;
    }
    beginPortalTravel();
}

void IntegratedServer::beginPortalTravel() {
    const ::world::Dimension from = playerDimension_;
    if (portalTravelIsEnd_) {
        // End crossings have fixed anchors: the stronghold portal leads to
        // the End spawn platform; the End exit portal leads back to the
        // stored Overworld position.
        double px = 0.0, pz = 0.0;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            px = playerX_;
            pz = playerZ_;
        }
        world::ServerWorld* target = ensureWorld(
            from == ::world::Dimension::End ? ::world::Dimension::Overworld
                                            : ::world::Dimension::End);
        if (!target) return;
        world::ServerChunkManager* manager = chunkManagerFor(
            from == ::world::Dimension::End ? ::world::Dimension::Overworld
                                            : ::world::Dimension::End);
        if (!manager) return;
        const double ax = from == ::world::Dimension::End && endReturnValid_
                              ? endReturnX_ : (from == ::world::Dimension::End ? px : 100.0);
        const double az = from == ::world::Dimension::End && endReturnValid_
                              ? endReturnZ_ : (from == ::world::Dimension::End ? pz : 0.0);
        manager->requestChunksWarmup(
            static_cast<int>(std::floor(ax / 16.0)),
            static_cast<int>(std::floor(az / 16.0)), 3);
        portalTravelDelayTicks_ = 40;
        return;
    }
    const ::world::Dimension to = ::world::otherDimension(from);
    if (to == from || to == ::world::Dimension::End) return;

    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        py = playerY_;
        pz = playerZ_;
    }
    // Java: the Nether is 1/8 scale, so positions divide/multiply by 8.
    const double scale = ::world::coordinateScale(to) / ::world::coordinateScale(from);
    const double tx = px * scale;
    const double tz = pz * scale;

    // Create the destination world (cheap: no chunks yet) and queue chunk
    // generation around the arrival point on its worker pool. The crossing
    // itself is deferred by portalTravelDelayTicks_ so createPortal's
    // getBlock/setBlock calls hit already-generated terrain instead of
    // synchronously generating Nether chunks on this thread.
    world::ServerWorld* targetWorld = ensureWorld(to);
    if (!targetWorld) return;
    world::ServerChunkManager* manager = chunkManagerFor(to);
    if (!manager) return;
    // Warmup-only: generate around the arrival point without streaming
    // packets to a client that is still in the other dimension. Radius 2
    // (13 chunks, circular) covers the portal frame plus a small margin —
    // Nether generation is heavy enough that a bigger warmup pegs every
    // core and freezes the client; the rest streams after the crossing.
    manager->requestChunksWarmup(
        static_cast<int>(std::floor(tx / 16.0)),
        static_cast<int>(std::floor(tz / 16.0)), 2);
    portalTravelDelayTicks_ = 40; // ~2s at 20 TPS
}

void IntegratedServer::travelThroughPortal() {
    if (portalTravelIsEnd_) {
        travelEndPortal();
        return;
    }
    const ::world::Dimension from = playerDimension_;
    const ::world::Dimension to = ::world::otherDimension(from);
    if (to == from || to == ::world::Dimension::End) return;

    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        py = playerY_;
        pz = playerZ_;
    }
    // Java: the Nether is 1/8 scale, so positions divide/multiply by 8.
    const double scale = ::world::coordinateScale(to) / ::world::coordinateScale(from);
    const double tx = px * scale;
    const double tz = pz * scale;

    world::ServerWorld* targetWorld = ensureWorld(to);
    if (!targetWorld) return;

    // Java PortalForcer: reuse a portal near the destination if one exists,
    // otherwise build a new obsidian frame portal.
    std::array<int, 3> dest{};
    if (const auto found = findPortalNear(*targetWorld, tx, py, tz)) {
        dest = *found;
    } else {
        const auto created = createPortal(*targetWorld, tx, py, tz);
        if (!created) return;
        dest = *created;
    }

    // Packet order matters: the client swaps its world snapshot on
    // DimensionChange before the teleport and the new dimension's chunk
    // stream arrive.
    double destX = 0.0, destY = 0.0, destZ = 0.0;
    float destYaw = 0.0f, destPitch = 0.0f;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerX_ = dest[0] + 0.5;
        playerY_ = dest[1] + 1.0;
        playerZ_ = dest[2] + 0.5;
        playerOnGround_ = false;
        fallDistance_ = 0.0;
        destX = playerX_;
        destY = playerY_;
        destZ = playerZ_;
        destYaw = playerYaw_;
        destPitch = playerPitch_;
    }
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            auto dimensionPacket =
                std::make_shared<::network::packet::s2c::play::DimensionChangeS2CPacket>();
            dimensionPacket->dimension = ::world::dimensionName(to);
            networkHandler_->sendPacket(dimensionPacket);

            auto packet = std::make_shared<::network::packet::s2c::play::PlayerPositionLookS2CPacket>();
            packet->x = destX;
            packet->y = destY;
            packet->z = destZ;
            packet->yaw = destYaw;
            packet->pitch = destPitch;
            packet->teleportId = nextTeleportId_++;
            networkHandler_->sendPacket(packet);
        }
    }
    // Java Entity.getDefaultNetherPortalCooldown() = 300 ticks (15s).
    // portalCooldownTicks_ = 300;
    portalCooldownTicks_ = 1;
    setActiveDimension(to);
}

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
    if (dragonType < 0) return;
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        for (const auto& [id, animal] : animals_) {
            if (animal && !animal->isDead() &&
                animal->getTypeId() == dragonType &&
                animal->getDimension() == ::world::Dimension::End) {
                // Fight already running (e.g. rejoin): re-add the boss bar
                // if this session hasn't sent it yet, like Java's
                // EnderDragonFight re-showing the bar on fight load.
                if (!dragonBossBarSent_) {
                    const float fraction = animal->getMaxHealth() > 0.0f
                        ? animal->getHealth() / animal->getMaxHealth() : 1.0f;
                    sendDragonBossBarAdd(fraction);
                }
                return;
            }
        }
    }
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
    dragonFight_[entityId] = DragonFightState{};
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
    // Java EndSpikeFeature spawns an EnderCrystalEntity on each guarded
    // pillar (exactly two per world). They sit on the bedrock cap.
    const int crystalType = ::entity::EntityTypes::idForIdentifier(
        "minecraft:ender_crystal");
    if (crystalType >= 0) {
        for (const auto& spike : ::world::ChunkSerializer::endSpikes(worldSeed_)) {
            if (!spike.guarded) continue;
            const double cx = spike.centerX + 0.5;
            const double cy = spike.height + 1.0;
            const double cz = spike.centerZ + 0.5;
            std::int32_t crystalId = 0;
            {
                std::lock_guard<std::mutex> lock(animalsMutex_);
                crystalId = 2000000000;
                while (animals_.find(crystalId) != animals_.end()) ++crystalId;
                auto crystal = std::make_shared<entity::PassiveAnimalEntity>(
                    crystalType, crystalId, cx, cy, cz);
                crystal->setDimension(::world::Dimension::End);
                animals_.emplace(crystalId, std::move(crystal));
            }
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) {
                auto packet = std::make_shared<::network::packet::s2c::play::EntitySpawnS2CPacket>();
                packet->id = crystalId;
                packet->x = cx; packet->y = cy; packet->z = cz;
                packet->entityData = crystalType;
                packet->dimension = static_cast<int>(::world::Dimension::End);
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

void IntegratedServer::generateEndExitPortal() {
    // Java EndPortalFeature at EndPortalFeature.ORIGIN (0,0): a 5x5 bedrock
    // ring around a 3x3 end_portal sunk one block into the terrain, with
    // a bedrock column and wall torches on top. Only generated after the
    // dragon is killed (EnderDragonFight.dragonKilled).
    world::ServerWorld* end = ensureWorld(::world::Dimension::End);
    if (!end) return;
    const std::uint16_t portalId = static_cast<std::uint16_t>(
        block::Blocks::fromName("minecraft:end_portal").id);
    const std::uint16_t endStoneId = static_cast<std::uint16_t>(block::BlockId::END_STONE);
    const std::uint16_t bedrockId = static_cast<std::uint16_t>(block::BlockId::BEDROCK);

    // pos = world top position at the origin (first air above ground).
    int posY = ::world::ChunkSerializer::endSurfaceY(worldSeed_, 0, 0);
    if (posY <= 0) posY = 64;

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
                    place(bx, by, bz, bl ? portalId : bedrockId);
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

void IntegratedServer::tickEnderDragon(std::int32_t entityId,
                                       entity::PassiveAnimalEntity& dragon) {
    // Simplified EnderDragonEntity: orbits the exit-portal origin like
    // Java's peacetime flight, and periodically DIVES at the player
    // (Java's strafe/charge phases collapsed into one attack). No crystal
    // healing, breath damage, or part hitboxes yet.
    DragonFightState& st = dragonFight_[entityId];
    // Boss bar progress mirrors the dragon's health fraction (Java's
    // bossEvent(BossBar.Color...) updates on damage).
    sendDragonBossBarProgress(dragon.getHealth(), dragon.getMaxHealth());
    st.angle += 0.022;   // ~12.7s per orbit at 20 TPS
    const double radius = 26.0 + std::sin(st.angle * 0.31) * 6.0;
    const double orbitX = std::cos(st.angle) * radius;
    const double orbitZ = std::sin(st.angle) * radius;
    const double orbitY = 76.0 + std::sin(st.angle * 0.53) * 8.0;
    const float orbitYaw = static_cast<float>(
        std::atan2(std::sin(st.angle), std::cos(st.angle)) * 180.0 / M_PI);

    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    const double pdx = px - orbitX, pdz = pz - orbitZ;
    const bool playerNear = pdx * pdx + pdz * pdz < 48.0 * 48.0;

    if (st.mode == 0) {
        // Orbit; every ~12s near the player, start a 3s dive.
        if (st.cooldown > 0) --st.cooldown;
        else if (playerNear && (st.modeTicks++ % 240) == 0) {
            st.mode = 1; st.modeTicks = 0; st.hitPlayer = false;
            st.sx = orbitX; st.sy = orbitY; st.sz = orbitZ;
            st.tx = px; st.ty = py + 1.0; st.tz = pz;
        }
        dragon.setPosition(orbitX, orbitY, orbitZ, orbitYaw, 0.0f);
        return;
    }

    // Dive: ease from the orbit point to the captured player position.
    ++st.modeTicks;
    constexpr int kDiveTicks = 60;
    if (st.modeTicks >= kDiveTicks) {
        st.mode = 0; st.cooldown = 200; st.modeTicks = 0;
        dragon.setPosition(orbitX, orbitY, orbitZ, orbitYaw, 0.0f);
        return;
    }
    const double t = st.modeTicks / static_cast<double>(kDiveTicks);
    const double e = t * t * (3.0 - 2.0 * t);   // smoothstep
    const double dx = st.tx - st.sx, dy = st.ty - st.sy, dz = st.tz - st.sz;
    const double nx = st.sx + dx * e;
    const double ny = std::max(30.0, st.sy + dy * e);
    const double nz = st.sz + dz * e;
    const float yaw = static_cast<float>(
        std::atan2(-dx, dz) * 180.0 / M_PI);
    dragon.setPosition(nx, ny, nz, yaw, 0.0f);

    // Contact damage once per dive when the dragon reaches the player
    // (Java EnderDragonEntity melee; 6.0 approximates its attack damage).
    if (!st.hitPlayer) {
        const double ddx = nx - px, ddz = nz - pz;
        if (ddx * ddx + ddz * ddz < 25.0 && ny > py - 1.0 && ny < py + 6.0) {
            st.hitPlayer = true;
            {
                std::lock_guard<std::mutex> lock(playerStateMutex_);
                playerVitals_.health = std::max(
                    0.0f, playerVitals_.health - reduceDamageByArmor(6.0f));
            }
            syncVitalsIfChanged();
        }
    }
}

void IntegratedServer::travelEndPortal() {
    const ::world::Dimension from = playerDimension_;
    ::world::Dimension to;
    double dx = 0.0, dy = 0.0, dz = 0.0;
    float yaw = 0.0f, pitch = 0.0f;

    if (from == ::world::Dimension::End) {
        to = ::world::Dimension::Overworld;
        if (endReturnValid_) {
            dx = endReturnX_; dy = endReturnY_; dz = endReturnZ_;
            yaw = endReturnYaw_; pitch = endReturnPitch_;
        } else {
            // No recorded return: fall back to safe terrain near origin.
            const int sy = ::world::ChunkSerializer::surfaceYAfterCavesSolid(
                worldSeed_, 8, 8);
            dx = 8.5; dy = (sy > 0 ? sy + 1 : 64); dz = 8.5;
            yaw = 0.0f; pitch = 0.0f;
        }
    } else {
        to = ::world::Dimension::End;
        // Remember where to return (Java keeps your Overworld position).
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            endReturnX_ = playerX_; endReturnY_ = playerY_; endReturnZ_ = playerZ_;
            endReturnYaw_ = playerYaw_; endReturnPitch_ = playerPitch_;
            endReturnValid_ = true;
            yaw = playerYaw_; pitch = playerPitch_;
        }
        // Java ServerPlayerEntity.changeDimension -> THE_END: the player
        // is placed at the forced spawn point (100,50,0) minus one block
        // with yaw 90, and a 5x5 obsidian platform is stamped at y=48
        // (air cleared y49-51) on every End entry.
        dx = 100.0; dy = 49.0; dz = 0.0;
        yaw = 90.0f; pitch = 0.0f;
    }

    world::ServerWorld* targetWorld = ensureWorld(to);
    if (!targetWorld) return;
    if (to == ::world::Dimension::End) {
        ensureEndDragonFight();
        // Java changeDimension platform loop: t,u in [-2,2], v in [-1,3);
        // w = o+u, x = p+v, z = q-t -> obsidian at y=48, air at y49-51.
        const std::uint16_t obsidianId = static_cast<std::uint16_t>(block::BlockId::OBSIDIAN);
        const std::uint16_t airId = static_cast<std::uint16_t>(block::BlockId::AIR);
        std::vector<std::array<int, 3>> platformUpdates;
        for (int t = -2; t <= 2; ++t) {
            for (int u = -2; u <= 2; ++u) {
                for (int v = -1; v < 3; ++v) {
                    const int wx = 100 + u;
                    const int wy = 49 + v;
                    const int wz = 0 - t;
                    const std::uint16_t id = v < 0 ? obsidianId : airId;
                    if (targetWorld->getBlock(wx, wy, wz) == id) continue;
                    if (!targetWorld->setBlock(wx, wy, wz, id)) continue;
                    platformUpdates.push_back({wx, wy, wz});
                }
            }
        }
        for (const auto& u : platformUpdates)
            sendBlockUpdate(u[0], u[1], u[2],
                            targetWorld->getBlock(u[0], u[1], u[2]), to);
    }

    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerX_ = dx; playerY_ = dy; playerZ_ = dz;
        playerYaw_ = yaw; playerPitch_ = pitch;
        playerOnGround_ = false;
        fallDistance_ = 0.0;
    }
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            auto dimensionPacket =
                std::make_shared<::network::packet::s2c::play::DimensionChangeS2CPacket>();
            dimensionPacket->dimension = ::world::dimensionName(to);
            networkHandler_->sendPacket(dimensionPacket);

            auto packet = std::make_shared<::network::packet::s2c::play::PlayerPositionLookS2CPacket>();
            packet->x = dx; packet->y = dy; packet->z = dz;
            packet->yaw = yaw; packet->pitch = pitch;
            packet->teleportId = nextTeleportId_++;
            networkHandler_->sendPacket(packet);
        }
    }
    portalCooldownTicks_ = 1;
    portalTravelIsEnd_ = false;
    setActiveDimension(to);
}

std::optional<std::array<int, 3>> IntegratedServer::findPortalNear(
        world::ServerWorld& world, double x, double y, double z) const {
    // Java searches a 128-block radius for an existing portal frame.
    const auto candidates = world.portalBlocksNear(
        static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)),
        static_cast<int>(std::floor(z)), 128);
    if (candidates.empty()) return std::nullopt;
    std::array<int, 3> best{};
    double bestDistance = std::numeric_limits<double>::max();
    for (const auto& candidate : candidates) {
        const double dx = candidate[0] + 0.5 - x;
        const double dy = candidate[1] + 0.5 - y;
        const double dz = candidate[2] + 0.5 - z;
        const double distance = dx * dx + dy * dy + dz * dz;
        if (distance < bestDistance) {
            bestDistance = distance;
            best = candidate;
        }
    }
    // portalBlocksNear returns ANY of the 6 interior cells. The arrival
    // position is dest + (0.5, 1.0, 0.5), so a middle/top-row cell would
    // drop the player's feet inside the obsidian frame (suffocation).
    // Walk down to the bottom interior row like createPortal's return.
    int bottomY = best[1];
    while (bottomY > 0 &&
           isNetherPortalBlock(world.getBlock(best[0], bottomY - 1, best[2]))) {
        --bottomY;
    }
    return std::array<int, 3>{best[0], bottomY, best[2]};
}

std::optional<std::array<int, 3>> IntegratedServer::createPortal(
        world::ServerWorld& world, double x, double y, double z) {
    // Java PortalForcer.createPortal: a 2x3 interior ringed by obsidian
    // (4x5 total). Find a solid floor near the target height first.
    const std::uint16_t obsidian = static_cast<std::uint16_t>(block::BlockId::OBSIDIAN);
    // Interior spans X and is thin in Z -> NetherPortalBlock.AXIS = x
    // (Java PortalForcer sets AXIS to the axis the portal plane spans).
    const std::uint16_t portalId = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:nether_portal", {{"axis", "x"}}));
    const int cx = static_cast<int>(std::floor(x));
    const int cz = static_cast<int>(std::floor(z));

    int floorY = -1;
    // Scan the whole column from just under the bedrock roof downward:
    // the arrival Y is an Overworld height and says nothing about where
    // the Nether surface is, so searching only near it buries the frame
    // inside netherrack. Scanning from the top finds the actual surface
    // (or the highest cave floor) like Java's PortalForcer position search.
    const int startY = 190;
    for (int yy = startY; yy > 8; --yy) {
        const std::uint16_t below = world.getBlock(cx, yy - 1, cz);
        const std::uint16_t at = world.getBlock(cx, yy, cz);
        const auto& belowDef = block::Blocks::fromRawId(below);
        const auto& atDef = block::Blocks::fromRawId(at);
        if (belowDef.solid && !belowDef.fluid &&
            !atDef.solid && !atDef.fluid) {
            floorY = yy;
            break;
        }
    }
    // Java PortalForcer fallback: when no clean spot exists it still
    // builds the frame at a clamped height instead of giving up —
    // without this the crossing silently aborts and the player is stuck
    // inside the portal.
    if (floorY < 0) {
        floorY = std::clamp(static_cast<int>(std::floor(y)), 64, 200);
    }

    // Interior is x in [cx-1, cx], z fixed at cz, y in [floorY, floorY+2];
    // the obsidian frame wraps it one block wider and taller.
    const int x0 = cx - 1;   // interior left
    const int x1 = cx;       // interior right
    const int y0 = floorY;   // interior bottom
    const int y1 = floorY + 2; // interior top
    const int portalZ = cz;

    auto setPortal = [&](int px, int py, int pz, std::uint16_t id) {
        world.setBlock(px, py, pz, id);
    };
    // Clear the interior (2x3) to air, then ring it with obsidian.
    for (int py = y0; py <= y1; ++py)
        for (int px = x0; px <= x1; ++px)
            setPortal(px, py, portalZ, static_cast<std::uint16_t>(block::BlockId::AIR));
    // Frame: bottom row y0-1, top row y1+1, sides x0-1 and x1+1 across
    // y0-1 .. y1+1, including the four corners.
    for (int px = x0 - 1; px <= x1 + 1; ++px) {
        setPortal(px, y0 - 1, portalZ, obsidian);
        setPortal(px, y1 + 1, portalZ, obsidian);
    }
    for (int py = y0 - 1; py <= y1 + 1; ++py) {
        setPortal(x0 - 1, py, portalZ, obsidian);
        setPortal(x1 + 1, py, portalZ, obsidian);
    }
    // Interior portal blocks. axis "x" matches a portal plane spanning X
    // (thin in Z) in the blockstate variants.
    for (int py = y0; py <= y1; ++py)
        for (int px = x0; px <= x1; ++px)
            setPortal(px, py, portalZ, portalId);

    // Return the bottom-centre of the interior: where an arriving player
    // should stand.
    return std::array<int, 3>{(x0 + x1) / 2, y0, portalZ};
}

void IntegratedServer::ensureNetherSpawn() {
    if (netherSpawnComputed_) return;
    netherSpawnComputed_ = true;
    world::ServerWorld* nether = ensureWorld(::world::Dimension::Nether);
    if (!nether) return;
    // Java picks a safe surface column near the origin: netherrack floor
    // with two passable blocks above, lava avoided.
    const auto passable = [nether](int x, int y, int z) {
        const auto& def = block::Blocks::fromRawId(nether->getBlock(x, y, z));
        return !def.solid && !def.fluid;
    };
    const auto safeFloor = [nether, &passable](int x, int z) -> int {
        for (int y = 120; y > 8; --y) {
            const auto& floorDef = block::Blocks::fromRawId(nether->getBlock(x, y - 1, z));
            const auto& atDef = block::Blocks::fromRawId(nether->getBlock(x, y, z));
            const auto& headDef = block::Blocks::fromRawId(nether->getBlock(x, y + 1, z));
            if (!floorDef.solid || floorDef.fluid) continue;
            if (atDef.solid || atDef.fluid) continue;
            if (headDef.solid || headDef.fluid) continue;
            if (passable(x, y + 2, z)) return y;
        }
        return -1;
    };
    for (int radius = 0; radius <= 64 && netherSpawnY_ < 0; ++radius) {
        for (int dx = -radius; dx <= radius && netherSpawnY_ < 0; ++dx) {
            for (int dz = -radius; dz <= radius; ++dz) {
                if (std::max(std::abs(dx), std::abs(dz)) != radius) continue;
                const int y = safeFloor(dx, dz);
                if (y > 0) {
                    netherSpawnX_ = dx;
                    netherSpawnY_ = y;
                    netherSpawnZ_ = dz;
                    break;
                }
            }
        }
    }
    if (netherSpawnY_ < 0) {
        // Fallback: open cavern near y=64 (still inside the netherrack band).
        netherSpawnX_ = 0;
        netherSpawnY_ = 64;
        netherSpawnZ_ = 0;
    }
}

void IntegratedServer::resendEntitiesForDimension(::world::Dimension dimension) {
    if (!networkHandler_) return;
    double px = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        pz = playerZ_;
    }
    constexpr double radiusSquared = 128.0 * 128.0;
    std::vector<std::shared_ptr<::network::Packet>> packets;
    {
        std::lock_guard<std::mutex> animalsLock(animalsMutex_);
        for (const auto& [entityId, animal] : animals_) {
            if (!animal || animal->isDead() || animal->getDimension() != dimension) continue;
            const double dx = animal->getX() - px;
            const double dz = animal->getZ() - pz;
            if (dx * dx + dz * dz > radiusSquared) continue;
            auto spawnPacket = std::make_shared<::network::packet::s2c::play::EntitySpawnS2CPacket>();
            spawnPacket->id = entityId;
            spawnPacket->x = animal->getX();
            spawnPacket->y = animal->getY();
            spawnPacket->z = animal->getZ();
            spawnPacket->entityData = animal->getTypeId();
            spawnPacket->dimension = static_cast<int>(dimension);
            packets.push_back(std::move(spawnPacket));
        }
    }
    {
        std::lock_guard<std::mutex> itemsLock(droppedItemsMutex_);
        for (const auto& entry : droppedItems_) {
            if (entry.dimension != dimension) continue;
            const auto& item = entry.item;
            const double dx = item->getX() - px;
            const double dz = item->getZ() - pz;
            if (dx * dx + dz * dz > radiusSquared) continue;
            auto spawnPacket = std::make_shared<::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
            spawnPacket->entityId = item->getId();
            spawnPacket->itemId = item->getItemId();
            spawnPacket->count = item->getCount();
            spawnPacket->x = item->getX();
            spawnPacket->y = item->getY();
            spawnPacket->z = item->getZ();
            spawnPacket->dimension = static_cast<int>(dimension);
            packets.push_back(std::move(spawnPacket));
        }
    }
    if (packets.empty()) return;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    for (const auto& packet : packets) networkHandler_->sendPacket(packet);
}

void IntegratedServer::connectToNetwork(::network::InMemoryNetworkBridge& bridge) {
    // Set up server's send callback to send to client
    networkHandler_ = std::make_shared<network::ServerPlayNetworkHandler>(
        [&bridge](const ::network::Packet& packet) {
            bridge.sendServerToClient(packet);
        }
    );
    configureHandlerCallbacks();

    // Chunks generated between setSavedPlayer's request and this connect
    // had no handler to send to but were already marked sent — forget the
    // sent set and re-stream everything in view so join has no holes.
    // (Same fix attachHandler applies on the dedicated-server path.)
    if (chunkManager_) chunkManager_->clearSentChunks();
    double jx = 0.0, jz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        jx = playerX_;
        jz = playerZ_;
    }
    requestChunksAroundPlayer(jx, jz, lastViewDistance_);

    // Set up bridge to route client packets to server (single shared dispatch)
    bridge.setClientToServerCallback([this](const ::network::Packet& packet) {
        networkHandler_->handlePacket(packet);
    });
    loadPersistedEntities();
}

void IntegratedServer::attachHandler(std::shared_ptr<::server::network::ServerPlayNetworkHandler> handler) {
    networkHandler_ = std::move(handler);
    configureHandlerCallbacks();
    // Chunks generated between setSavedPlayer's request and this attach
    // had no handler to send to but were already marked sent — forget the
    // sent set and re-stream everything in view so join has no holes.
    if (chunkManager_) chunkManager_->clearSentChunks();
    double jx = 0.0, jz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        jx = playerX_; jz = playerZ_;
    }
    requestChunksAroundPlayer(jx, jz, lastViewDistance_);
}

void IntegratedServer::configureAutosave(std::shared_ptr<::world::WorldSaveHandler> saveHandler,
                                          std::string playerUuid, std::string gameMode,
                                          std::string levelName, int spawnX, int spawnY, int spawnZ) {
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        saveHandler_ = std::move(saveHandler);
        savePlayerUuid_ = std::move(playerUuid);
        saveGameMode_ = std::move(gameMode);
        saveLevelName_ = std::move(levelName);
        saveSpawnX_ = spawnX;
        saveSpawnY_ = spawnY;
        saveSpawnZ_ = spawnZ;
        if (autosaveRunning_ || !saveHandler_) return;
        autosaveRunning_ = true;
    }
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerX_ = spawnX;
        playerY_ = spawnY;
        playerZ_ = spawnZ;
    }

    autosaveThread_ = std::thread([this]() {
        std::unique_lock<std::mutex> lock(autosaveMutex_);
        while (!autosaveCondition_.wait_for(lock, std::chrono::seconds(5), [this]() {
            return !autosaveRunning_;
        })) {
            lock.unlock();
            saveBasicData();
            lock.lock();
        }
    });
}

void IntegratedServer::configureHandlerCallbacks() {
    networkHandler_->setGameModeId(saveGameMode_ == "creative" ? 1 : saveGameMode_ == "adventure" ? 2 :
                                   saveGameMode_ == "spectator" ? 3 : 0);
    networkHandler_->setPlayerPositionCallback([this](double x, double y, double z,
                                                       float yaw, float pitch, bool onGround) {
        updatePlayerPosition(x, y, z, yaw, pitch, onGround);
    });
    networkHandler_->setChunkRequestCallback([this](double x, double z, int viewDistance) {
        requestChunksAroundPlayer(x, z, viewDistance);
    });
    networkHandler_->setPlayerActionCallback([this](const auto& packet) {
        handlePlayerAction(packet);
    });
    networkHandler_->setBlockInteractCallback([this](const auto& packet, int selectedSlot) {
        handleBlockInteract(packet, selectedSlot);
    });
    networkHandler_->setItemUseCallback([this](const auto& packet) {
        handleInteractItem(packet);
    });
    networkHandler_->setSelectedSlotCallback([this](int selectedSlot) {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        playerInventory_.setSelectedSlot(selectedSlot);
    });
    networkHandler_->setInventorySlotCallback([this](int slot, const inventory::ItemStack& stack) {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        playerInventory_.setSlotByIndex(slot, stack);
    });
    networkHandler_->setEntityAttackCallback([this](int entityId, float damage, float knockbackX,
                                                    float knockbackZ, bool critical, bool strong,
                                                    bool sprintKnockback) {
        return handleAnimalAttack(entityId, damage, knockbackX, knockbackZ,
                                  critical, strong, sprintKnockback);
    });
    networkHandler_->setRespawnCallback([this]() {
        respawnPlayer();
    });
}

void IntegratedServer::handlePlayerAction(
    const ::network::packet::c2s::play::PlayerActionC2SPacket& packet) {
    using Action = ::network::packet::c2s::play::PlayerActionC2SPacket::Action;
    if (packet.action == Action::RELEASE_USE_ITEM) {
        // Java: releasing the use button stops eating/drinking early.
        stopUsingItem();
        return;
    }
    if (!serverWorld_ || packet.action != Action::STOP_DESTROY_BLOCK) return;
    const std::uint16_t targetId =
        serverWorld_->getBlock(packet.blockX, packet.blockY, packet.blockZ);
    // Fluids have no collision shape — they can't be mined (Java).
    if (targetId == 0 || block::Blocks::fromRawId(targetId).fluid) return;
    // Nether portal cells can't be mined directly (Java's
    // NetherPortalBlock.getPickStack returns EMPTY and the block only
    // pops when its obsidian frame breaks — handled by ServerWorld's
    // neighbor validation in setBlockRaw).
    if (isNetherPortalBlock(targetId) || isEndPortalBlock(targetId)) return;
    // Java: breaking a block rolls its loot table and spawns item entities.
    // Creative/spectator players don't collect drops.
    if (saveGameMode_ != "creative" && saveGameMode_ != "spectator") {
        dropBlockLoot(targetId, packet.blockX + 0.5, packet.blockY + 0.5, packet.blockZ + 0.5);
    }
    if (serverWorld_->setBlock(packet.blockX, packet.blockY, packet.blockZ, 0)) {
        sendBlockUpdate(packet.blockX, packet.blockY, packet.blockZ, 0, playerDimension_);
    }
}

void IntegratedServer::handleBlockInteract(
    const ::network::packet::c2s::play::PlayerInteractBlockC2CPacket& packet,
    int selectedSlot) {
    if (!serverWorld_ || selectedSlot < 0 || selectedSlot >= inventory::PlayerInventory::HOTBAR_SIZE)
        return;

    // Java DoorBlock.onUse: clicking a door toggles both halves. Runs
    // before item use so it works with an empty hand.
    {
        const std::uint16_t doorId =
            serverWorld_->getBlock(packet.blockX, packet.blockY, packet.blockZ);
        const auto& doorDef = block::Blocks::fromRawId(doorId);
        if (doorDef.name.size() >= 5 &&
            doorDef.name.compare(doorDef.name.size() - 5, 5, "_door") == 0) {
            auto flipDoor = [&](int x, int y, int z, std::uint16_t id) {
                const std::string key = block::Blocks::stateKeyOf(
                    static_cast<block::BlockId>(id));
                if (key.empty()) return;
                std::unordered_map<std::string, std::string> props;
                std::size_t start = 0;
                while (start <= key.size()) {
                    const std::size_t sep = key.find(';', start);
                    const std::string kv = key.substr(
                        start, sep == std::string::npos
                                   ? std::string::npos
                                   : sep - start);
                    const std::size_t eq = kv.find('=');
                    if (eq != std::string::npos)
                        props[kv.substr(0, eq)] = kv.substr(eq + 1);
                    if (sep == std::string::npos) break;
                    start = sep + 1;
                }
                props["open"] = props["open"] == "true" ? "false" : "true";
                const std::uint16_t next = static_cast<std::uint16_t>(
                    block::Blocks::stateId(doorDef.name, props));
                serverWorld_->setBlock(x, y, z, next);
                sendBlockUpdate(x, y, z, next, playerDimension_);
            };
            flipDoor(packet.blockX, packet.blockY, packet.blockZ, doorId);
            const std::string key = block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(doorId));
            const int otherY =
                packet.blockY + (key.find("half=upper") != std::string::npos ? -1 : 1);
            const std::uint16_t otherId =
                serverWorld_->getBlock(packet.blockX, otherY, packet.blockZ);
            if (block::Blocks::fromRawId(otherId).name == doorDef.name)
                flipDoor(packet.blockX, otherY, packet.blockZ, otherId);
            return;
        }
    }

    // Java: ServerPlayerInteractionManager.interactBlock — the held item's
    // useOnBlock runs first; PASS falls through to use() like the client's
    // doItemUse does for interactItem.
    inventory::ItemStack stack;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        playerInventory_.setSelectedSlot(selectedSlot);
        stack = playerInventory_.getMainHandStack();
    }
    if (stack.isEmpty()) return;

    item::Item* itemObj = inventory::ItemRegistry::itemForId(stack.item);
    if (!itemObj) return;

    item::ItemUsageContext context;
    context.world = serverWorld_;
    context.stack = &stack;
    context.inventory = &playerInventory_;
    context.slot = selectedSlot;
    context.hand = packet.hand;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        context.playerX = playerX_;
        context.playerY = playerY_;
        context.playerZ = playerZ_;
        context.yaw = playerYaw_;
        context.pitch = playerPitch_;
        context.vitals = &playerVitals_;
        context.creative = networkHandler_ && networkHandler_->gameModeId() == 1;
    }
    context.blockX = packet.blockX;
    context.blockY = packet.blockY;
    context.blockZ = packet.blockZ;
    context.face = packet.face;
    context.hitX = packet.hitX;
    context.hitY = packet.hitY;
    context.hitZ = packet.hitZ;
    context.notifyBlockChanged = [this](int x, int y, int z, std::uint16_t state) {
        sendBlockUpdate(x, y, z, state, playerDimension_);
    };
    // Deferred: sendInventorySync locks inventoryMutex_, which is held
    // while item code runs — flag it and sync after releasing.
    bool stackChanged = false;
    context.notifyStackChanged = [&stackChanged]() { stackChanged = true; };
    context.throwEyeOfEnder = [this]() { return throwEyeOfEnder(); };

    // Hold the inventory lock for the whole interaction: item code may
    // mutate other slots (bucket swaps) through context.inventory.
    item::ActionResult result;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        result = itemObj->useOnBlock(context);
        if (result == item::ActionResult::PASS)
            result = itemObj->use(context);
        playerInventory_.setStack(selectedSlot, stack);
    }
    if (stackChanged) sendInventorySync();
    if (result == item::ActionResult::SUCCESS) {
        // Items with a use timer (food/drink) start "using"; the finish
        // fires from tickUsingItem after maxUseTime ticks.
        if (itemObj->getMaxUseTime() > 0) {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            usingItemId_ = stack.item;
            usingItemSlot_ = selectedSlot;
            usingItemTicksLeft_ = itemObj->getMaxUseTime();
        }
        sendVitalsUpdate();
    }
}

void IntegratedServer::handleInteractItem(
    const ::network::packet::c2s::play::PlayerInteractItemC2SPacket& packet) {
    if (!serverWorld_ || packet.hand < 0 || packet.hand > 1) return;

    // Java's doItemUse sends one packet per hand; the packet's hand field
    // selects main (selected hotbar slot) or off hand.
    const int hand = packet.hand;
    inventory::ItemStack stack;
    int slotIndex;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        slotIndex = hand == 0 ? playerInventory_.getSelectedSlot()
                              : inventory::PlayerInventory::OFFHAND_INDEX;
        stack = playerInventory_.getSlotByIndex(slotIndex);
    }
    if (stack.isEmpty()) return;

    item::Item* itemObj = inventory::ItemRegistry::itemForId(stack.item);
    if (!itemObj) return;

    item::ItemUsageContext context;
    context.world = serverWorld_;
    context.stack = &stack;
    context.inventory = &playerInventory_;
    context.slot = slotIndex;
    context.hand = hand;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        context.playerX = playerX_;
        context.playerY = playerY_;
        context.playerZ = playerZ_;
        context.yaw = playerYaw_;
        context.pitch = playerPitch_;
        context.vitals = &playerVitals_;
        context.creative = networkHandler_ && networkHandler_->gameModeId() == 1;
    }
    context.notifyBlockChanged = [this](int x, int y, int z, std::uint16_t state) {
        sendBlockUpdate(x, y, z, state, playerDimension_);
    };
    bool stackChanged = false;
    context.notifyStackChanged = [&stackChanged]() { stackChanged = true; };
    context.throwEyeOfEnder = [this]() { return throwEyeOfEnder(); };

    item::ActionResult result;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        result = itemObj->use(context);
        playerInventory_.setSlotByIndex(slotIndex, stack);
    }
    if (stackChanged) sendInventorySync();
    if (result == item::ActionResult::SUCCESS) {
        if (itemObj->getMaxUseTime() > 0) {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            usingItemId_ = stack.item;
            usingItemSlot_ = slotIndex;
            usingItemTicksLeft_ = itemObj->getMaxUseTime();
        }
        sendVitalsUpdate();
    }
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
        context.creative = networkHandler_ && networkHandler_->gameModeId() == 1;
    }
    context.notifyBlockChanged = [this](int x, int y, int z, std::uint16_t state) {
        sendBlockUpdate(x, y, z, state, playerDimension_);
    };
    bool stackChanged = false;
    context.notifyStackChanged = [&stackChanged]() { stackChanged = true; };

    {
        std::lock_guard<std::mutex> invLock(inventoryMutex_);
        inventory::ItemStack stack = playerInventory_.getSlotByIndex(slotIndex);
        if (stack.item != itemId) return; // switched items mid-use
        item::Item* itemObj = inventory::ItemRegistry::itemForId(itemId);
        if (!itemObj) return;
        context.stack = &stack;
        itemObj->finishUsing(context);
        playerInventory_.setSlotByIndex(slotIndex, stack);
    }
    sendVitalsUpdate();
    if (stackChanged) sendInventorySync();
}

void IntegratedServer::stopUsingItem() {
    std::lock_guard<std::mutex> lock(playerStateMutex_);
    usingItemId_ = 0;
    usingItemSlot_ = -1;
    usingItemTicksLeft_ = 0;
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

void IntegratedServer::respawnPlayer() {
    // Java PlayerManager.respawnPlayer is called with DimensionType.OVERWORLD
    // hardcoded on PERFORM_RESPAWN: death always sends you back to the
    // Overworld spawn, never the Nether (beds can't be placed there anyway).
    const double respawnX = saveSpawnX_ + 0.5;
    const double respawnY = saveSpawnY_;
    const double respawnZ = saveSpawnZ_ + 0.5;
    const bool dimensionSwitch = playerDimension_ != ::world::Dimension::Overworld;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerVitals_.health = playerVitals_.maxHealth;
        playerVitals_.foodLevel = 20;
        playerVitals_.saturation = 5.0f;
        playerVitals_.air = 300;
        playerX_ = respawnX;
        playerY_ = respawnY;
        playerZ_ = respawnZ;
        playerYaw_ = 0.0f;
        playerPitch_ = 0.0f;
        playerOnGround_ = false;
        fallDistance_ = 0.0;
    }
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        // Java drops inventory on death only when keepInventory is off; our
        // worlds always keep it (singleplayer default).
    }
    auto packet = std::make_shared<::network::packet::s2c::play::PlayerPositionLookS2CPacket>();
    packet->x = respawnX;
    packet->y = respawnY;
    packet->z = respawnZ;
    packet->yaw = 0.0f;
    packet->pitch = 0.0f;
    packet->teleportId = nextTeleportId_++;
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            if (dimensionSwitch) {
                // Same order as portal travel: the client swaps its world
                // snapshot on DimensionChange before the teleport lands.
                auto dimensionPacket =
                    std::make_shared<::network::packet::s2c::play::DimensionChangeS2CPacket>();
                dimensionPacket->dimension = ::world::dimensionName(::world::Dimension::Overworld);
                networkHandler_->sendPacket(dimensionPacket);
            }
            networkHandler_->sendPacket(packet);
        }
    }
    if (dimensionSwitch) {
        setActiveDimension(::world::Dimension::Overworld);
    } else {
        // Respawn can be far from the death position — stream the area
        // explicitly like /tp does.
        lastStreamChunkX_ = static_cast<int>(std::floor(respawnX / 16.0));
        lastStreamChunkZ_ = static_cast<int>(std::floor(respawnZ / 16.0));
        requestChunksAroundPlayer(respawnX, respawnZ, lastViewDistance_);
    }
    sendVitalsUpdate();
}

float IntegratedServer::reduceDamageByArmor(float damage) {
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
    const float armor = std::min(20.0f, static_cast<float>(armorPoints));
    const float reduction = std::min(
        20.0f, std::max(armor / 5.0f,
                        armor - damage / (2.0f + armorToughness / 4.0f)));
    return damage * (1.0f - reduction / 25.0f);
}

void IntegratedServer::tickPlayerVitals() {
    // Java: creative/spectator players are invulnerable (abilities.invulnerable).
    if (saveGameMode_ == "creative" || saveGameMode_ == "spectator") return;
    if (!serverWorld_) return;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (playerVitals_.health <= 0.0f) return; // Java: dead entities don't tick vitals
    }

    const auto applyArmor = [this](float damage) { return reduceDamageByArmor(damage); };

    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        py = playerY_;
        pz = playerZ_;
    }
    constexpr double kEyeHeight = 1.62;   // player standing eye height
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
                height = std::min(1.0f,
                    std::atoi(key.c_str() + p + 6) / 9.0f);
            }
            submerged = eyeY < static_cast<double>(ey) + height + 0.111;
        }
    }

    // Java FireBlock/LavaBlock entityInside: standing inside fire or lava
    // deals damage (1.0 fire, 4.0 lava per half-second, approximated per 10
    // ticks like the other hazard checks).
    bool inFire = false, inLava = false;
    {
        const auto& feetDef = block::Blocks::fromRawId(serverWorld_->getBlock(
            static_cast<int>(std::floor(px)),
            static_cast<int>(std::floor(py)),
            static_cast<int>(std::floor(pz))));
        inFire = feetDef.name == "minecraft:fire";
        inLava = feetDef.fluid && feetDef.name.find("lava") != std::string::npos;
    }

    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        // Java Entity.baseTick: y < -64 -> destroy(); LivingEntity.destroy
        // deals 4.0 OUT_OF_WORLD damage per tick (the End's void floor).
        if (py < -64.0) {
            playerVitals_.health = std::max(
                0.0f, playerVitals_.health - applyArmor(4.0f));
        }
        if (inFire || inLava) {
            if (++hazardTicks_ % 10 == 0) {
                playerVitals_.health = std::max(
                    0.0f, playerVitals_.health - applyArmor(inLava ? 4.0f : 1.0f));
            }
        } else {
            hazardTicks_ = 0;
        }
        if (insideWall) {
            // Java deals 1.0 IN_WALL damage per tick; damage i-frames halve the
            // effective rate, approximated here as one hit every 2 ticks.
            if (++suffocateTicks_ % 2 == 0) {
                playerVitals_.health = std::max(
                    0.0f, playerVitals_.health - applyArmor(1.0f));
            }
        } else {
            suffocateTicks_ = 0;
        }

        if (submerged) {
            // Java LivingEntity: air-1/tick; at -20 reset to 0 and take 2 drown.
            if (--playerVitals_.air == -20) {
                playerVitals_.air = 0;
                playerVitals_.health = std::max(
                    0.0f, playerVitals_.health - applyArmor(2.0f));
            }
        } else if (playerVitals_.air < 300) {
            // Java getNextAirOnLand: +4/tick up to maxAir.
            playerVitals_.air = std::min(300, playerVitals_.air + 4);
        }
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
    if (!networkHandler_) return;
    // Every packet round-trips through the in-memory bridge synchronously
    // (encode + decode + client dispatch on this thread), so sending all
    // slots per change is very expensive under input spam. Diff against
    // the last synced state and only send slots that actually changed.
    std::vector<std::pair<int, inventory::ItemStack>> slots;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        if (lastSyncedSlots_.size() != inventory::PlayerInventory::SLOT_COUNT)
            lastSyncedSlots_.assign(inventory::PlayerInventory::SLOT_COUNT, inventory::ItemStack{});
        for (int i = 0; i < inventory::PlayerInventory::SLOT_COUNT; ++i) {
            const auto& current = playerInventory_.getSlotByIndex(i);
            const auto& last = lastSyncedSlots_[i];
            if (current.item != last.item || current.count != last.count ||
                current.damage != last.damage) {
                lastSyncedSlots_[i] = current;
                slots.emplace_back(i, current);
            }
        }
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

bool IntegratedServer::handleAnimalAttack(int entityId, float damage, float knockbackX, float knockbackZ,
                                           bool critical, bool strong, bool sprintKnockback) {
    advanceAnimalsToNow();
    double playerX = 0.0;
    double playerY = 0.0;
    double playerZ = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerX = playerX_;
        playerY = playerY_;
        playerZ = playerZ_;
    }
    ::network::packet::s2c::play::EntityDamageS2CPacket response;
    std::string deadAnimalLootName;
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        const auto found = animals_.find(entityId);
        if (found == animals_.end() || found->second->isDead()) {
            ::util::Logger::info("Combat", "handleAnimalAttack: entity " + std::to_string(entityId) +
                                 (found == animals_.end() ? " not found (" + std::to_string(animals_.size()) + " animals)" : " is dead"));
            return false;
        }
        if (found->second->getDimension() != playerDimension_) return false;
        auto& animal = *found->second;
        const double dx = animal.getX() - playerX;
        const double dy = animal.getY() - playerY;
        const double dz = animal.getZ() - playerZ;
        if (dx * dx + dy * dy + dz * dz >= 36.0) {
            ::util::Logger::info("Combat", "handleAnimalAttack: entity " + std::to_string(entityId) + " too far");
            return false;
        }
        animal.damage(std::clamp(damage, 0.0f, 2.0f));
        const double knockbackStrength = std::hypot(knockbackX, knockbackZ);
        animal.applyKnockback(knockbackX, knockbackStrength, knockbackZ);
        response.entityId = entityId;
        response.health = animal.getHealth();
        response.dead = animal.isDead();
        response.x = animal.getX();
        response.y = animal.getY();
        response.z = animal.getZ();
        response.velocityX = animal.getVelocityX();
        response.velocityY = animal.getVelocityY();
        response.velocityZ = animal.getVelocityZ();
        response.critical = critical;
        response.strong = strong;
        response.sprintKnockback = sprintKnockback;
        if (animal.isDead()) {
            if (const auto* type = animal.getType()) deadAnimalLootName = type->identifier;
        }
    }
    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(std::make_shared<::network::packet::s2c::play::EntityDamageS2CPacket>(response));
    }
    if (response.dead && !deadAnimalLootName.empty()) {
        // Java: LivingEntity.dropLoot -> entity loot table.
        dropEntityLoot(deadAnimalLootName, response.x, response.y + 0.5, response.z);
    }
    return true;
}

void IntegratedServer::sendBlockUpdate(int x, int y, int z, std::uint16_t blockState,
                                       ::world::Dimension dimension) {
    if (!networkHandler_) return;
    auto packet = std::make_shared<::network::packet::s2c::play::BlockUpdateS2CPacket>();
    packet->blockX = x;
    packet->blockY = y;
    packet->blockZ = z;
    packet->blockState = blockState;
    packet->dimension = static_cast<int>(dimension);
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}

void IntegratedServer::updatePlayerPosition(double x, double y, double z,
                                            float yaw, float pitch, bool onGround) {
    // NOTE: animalLoop already advances animals every 50ms. Running
    // advanceAnimalsToNow here would serialize every movement packet
    // (20+/sec while walking) behind the animal thread's AI tick on
    // animalTickMutex_ — a major source of input-driven stalls.
    double oldX = 0.0, oldY = 0.0, oldZ = 0.0;
    float oldYaw = 0.0f, oldPitch = 0.0f;
    bool wasOnGround = false;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        prevPlayerX_ = playerX_;
        prevPlayerZ_ = playerZ_;
        oldX = playerX_;
        oldY = playerY_;
        oldZ = playerZ_;
        oldYaw = playerYaw_;
        oldPitch = playerPitch_;
        wasOnGround = playerOnGround_;
        playerX_ = x;
        playerY_ = y;
        playerZ_ = z;
        playerYaw_ = yaw;
        playerPitch_ = pitch;
        playerOnGround_ = onGround;
    }

    // Java ServerGamePacketListenerImpl "moved wrongly" check: when the
    // client's predicted position ends up inside solid blocks on the
    // SERVER's side of the world (a client-only ghost wall/block the server
    // never had), reject the move and teleport the player back to the last
    // good position instead of letting them clip into terrain. Only fires
    // when the new position collides but the old one didn't, so legitimate
    // moves are unaffected; spectators noclip.
    if (serverWorld_ && saveGameMode_ != "spectator") {
        const double halfWidth = 0.3;
        const double height = 1.8;
        const Math::Box newBox(x - halfWidth, y, z - halfWidth,
                               x + halfWidth, y + height, z + halfWidth);
        const Math::Box oldBox(oldX - halfWidth, oldY, oldZ - halfWidth,
                               oldX + halfWidth, oldY + height, oldZ + halfWidth);
        if (serverWorld_->collides(newBox) && !serverWorld_->collides(oldBox)) {
            {
                std::lock_guard<std::mutex> lock(playerStateMutex_);
                playerX_ = oldX;
                playerY_ = oldY;
                playerZ_ = oldZ;
                playerYaw_ = oldYaw;
                playerPitch_ = oldPitch;
            }
            auto correction =
                std::make_shared<::network::packet::s2c::play::PlayerPositionLookS2CPacket>();
            correction->x = oldX;
            correction->y = oldY;
            correction->z = oldZ;
            correction->yaw = oldYaw;
            correction->pitch = oldPitch;
            correction->teleportId = nextTeleportId_++;
            {
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                if (networkHandler_) networkHandler_->sendPacket(correction);
            }
            ::util::Logger::debug("Net",
                "Rejected move into blocks at [" + std::to_string(static_cast<int>(x)) + ", " +
                std::to_string(static_cast<int>(y)) + ", " +
                std::to_string(static_cast<int>(z)) + "] — corrected to previous position");
            return;
        }
    }

    // Java ServerChunkManager streams chunks as the player crosses chunk
    // borders. The client only requests on recenter/view-distance/dimension
    // changes, so without this the leading edge of the view stayed empty
    // (and trailing chunks were dropped client-side) until the next
    // recenter — chunks that "only appear after rejoining".
    {
        const int chunkX = static_cast<int>(std::floor(x / 16.0));
        const int chunkZ = static_cast<int>(std::floor(z / 16.0));
        if (chunkX != lastStreamChunkX_ || chunkZ != lastStreamChunkZ_) {
            lastStreamChunkX_ = chunkX;
            lastStreamChunkZ_ = chunkZ;
            requestChunksAroundPlayer(x, z, lastViewDistance_);
        }
    }

    // Java Entity.fall + LivingEntity.handleFallDamage: fallDistance grows
    // while airborne and descending; landing beyond 3 blocks deals
    // ceil(fallDistance - 3) damage (jumpBoost is always 0 for us).
    if (!onGround) {
        if (y < oldY) fallDistance_ += oldY - y;
    } else if (fallDistance_ > 0.0) {
        const double fall = fallDistance_;
        fallDistance_ = 0.0;
        // Java LivingEntity.causeFallDamage: no fall damage in water.
        bool inWater = false;
        if (serverWorld_ && saveGameMode_ != "creative" && saveGameMode_ != "spectator") {
            const int feetY = static_cast<int>(std::floor(y));
            const std::uint16_t feetId = serverWorld_->getBlock(
                static_cast<int>(std::floor(x)), feetY, static_cast<int>(std::floor(z)));
            const auto& feetDef = block::Blocks::fromRawId(feetId);
            inWater = feetDef.fluid && feetDef.name.find("water") != std::string::npos;
        }
        if (!inWater && fall > 3.0 && saveGameMode_ != "creative" &&
            saveGameMode_ != "spectator") {
            float damage = static_cast<float>(std::ceil(fall - 3.0));
            {
                std::lock_guard<std::mutex> lock(playerStateMutex_);
                if (playerVitals_.health > 0.0f) {
                    playerVitals_.health = std::max(
                        0.0f, playerVitals_.health - reduceDamageByArmor(damage));
                }
            }
            syncVitalsIfChanged();
        }
    }
    (void)wasOnGround;

    // Update command source
    server::command::CommandSource source;
    source.worldSeed = worldSeed_;
    source.x = static_cast<int>(x);
    source.z = static_cast<int>(z);
    source.y = y;
    source.yaw = yaw;
    source.pitch = pitch;
    source.biomeAt = biomeLookup_;
    source.inventory = &playerInventory_;
    source.sendInventorySlot = [this](int slot, const inventory::ItemStack& stack) {
        auto packet = std::make_shared<::network::packet::s2c::play::ContainerSlotUpdateS2CPacket>();
        packet->syncId = 0;
        packet->slot = slot;
        packet->stack = stack;
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    };
    source.teleportPlayer = [this](double tx, double ty, double tz,
                                   float tyaw, float tpitch) {
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            playerX_ = tx;
            playerY_ = ty;
            playerZ_ = tz;
            playerYaw_ = tyaw;
            playerPitch_ = tpitch;
        }
        auto packet = std::make_shared<::network::packet::s2c::play::PlayerPositionLookS2CPacket>();
        packet->x = tx;
        packet->y = ty;
        packet->z = tz;
        packet->yaw = tyaw;
        packet->pitch = tpitch;
        packet->teleportId = nextTeleportId_++;
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
        // A teleport can cross many chunks at once — the per-chunk-border
        // streaming trigger in updatePlayerPosition only fires on movement
        // packets, so stream the destination area explicitly (Java's
        // ServerPlayerEntity.teleport re-centres the chunk watcher).
        lastStreamChunkX_ = static_cast<int>(std::floor(tx / 16.0));
        lastStreamChunkZ_ = static_cast<int>(std::floor(tz / 16.0));
        requestChunksAroundPlayer(tx, tz, lastViewDistance_);
    };
    source.killPlayer = [this]() { killPlayer(); };
    source.killEntities = [this](const std::string& selector) -> int {
        // Java EntitySelector: "@e" with optional [type=...] filter, a bare
        // entity-type name, or a numeric entity id (entities have no UUID
        // here, so the int id is the closest equivalent).
        bool matchAll = false;
        bool hasType = false;
        std::string typeFilter;
        int idFilter = -1;
        std::string s = selector;
        if (s.rfind("@e", 0) == 0) {
            matchAll = true;
            const auto lb = s.find('[');
            const auto rb = s.rfind(']');
            if (lb != std::string::npos && rb != std::string::npos && rb > lb) {
                const std::string args = s.substr(lb + 1, rb - lb - 1);
                const auto eq = args.find('=');
                if (eq == std::string::npos ||
                    args.substr(0, eq) != "type") {
                    return -1;
                }
                typeFilter = args.substr(eq + 1);
                hasType = true;
            } else if (lb != std::string::npos || s.size() > 2) {
                return -1; // malformed @e selector
            }
        } else {
            bool digits = !s.empty() &&
                std::all_of(s.begin(), s.end(), [](char c) { return std::isdigit(c); });
            if (digits) {
                try { idFilter = std::stoi(s); }
                catch (...) { return -1; }
            } else {
                typeFilter = s;
                hasType = true;
            }
        }
        if (hasType) {
            // Accept "cow" and "minecraft:cow" interchangeably.
            const auto colon = typeFilter.rfind(':');
            const std::string bare = colon == std::string::npos
                ? typeFilter : typeFilter.substr(colon + 1);
            typeFilter = bare;
        }
        auto typeMatches = [&](int typeId) {
            const auto* def = entity::EntityTypes::byId(typeId);
            if (!def) return false;
            const auto colon = def->identifier.rfind(':');
            const std::string bare = colon == std::string::npos
                ? def->identifier : def->identifier.substr(colon + 1);
            return bare == typeFilter;
        };
        ::world::Dimension dim;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            dim = playerDimension_;
        }
        int killed = 0;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            for (auto& [id, animal] : animals_) {
                if (animal->getDimension() != dim || animal->isDead()) continue;
                const bool match = matchAll ||
                    (hasType && typeMatches(animal->getTypeId())) ||
                    (idFilter >= 0 && id == idFilter);
                if (match) {
                    animal->damage(1000.0f);
                    ++killed;
                }
            }
        }
        std::vector<int> killedItemIds;
        if (matchAll || (hasType && typeFilter == "item") ||
            (idFilter >= 0 && idFilter >= kDroppedItemIdBase)) {
            std::lock_guard<std::mutex> lock(droppedItemsMutex_);
            for (auto it = droppedItems_.begin(); it != droppedItems_.end();) {
                const bool match = it->dimension == dim &&
                    (matchAll ||
                     (hasType && typeFilter == "item") ||
                     (idFilter >= 0 && it->item->getId() == idFilter));
                if (match) {
                    killedItemIds.push_back(it->item->getId());
                    it = droppedItems_.erase(it);
                    ++killed;
                } else {
                    ++it;
                }
            }
        }
        if (!killedItemIds.empty()) {
            // pendingEntityDespawns_ is guarded by animalsMutex_; take it
            // only after droppedItemsMutex_ is released to keep lock order
            // consistent with dropLoot() (animals -> dropped items).
            std::lock_guard<std::mutex> alock(animalsMutex_);
            for (const int id : killedItemIds) pendingEntityDespawns_.push_back(id);
        }
        return killed;
    };
    source.spawnEntity = [this](int typeId, double x, double y, double z) {
        const auto* def = entity::EntityTypes::byId(typeId);
        if (!def || def->category == entity::EntityTypeDefinition::Category::Item) {
            return false;
        }
        ::world::Dimension dimension;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            dimension = playerDimension_;
        }
        std::int32_t entityId = 0;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            // Summoned ids start above the natural-spawn hash range and
            // skip any id already in use.
            entityId = 2000000000;
            while (animals_.find(entityId) != animals_.end()) ++entityId;
            auto animal = std::make_shared<entity::PassiveAnimalEntity>(
                typeId, entityId, x, y, z);
            animal->setDimension(dimension);
            animals_.emplace(entityId, std::move(animal));
        }
        auto packet = std::make_shared<::network::packet::s2c::play::EntitySpawnS2CPacket>();
        packet->id = entityId;
        packet->x = x;
        packet->y = y;
        packet->z = z;
        packet->entityData = typeId;
        packet->dimension = static_cast<int>(dimension);
        {
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) networkHandler_->sendPacket(packet);
        }
        return true;
    };
    networkHandler_->setCommandSource(source);
}

void IntegratedServer::setSavedPlayer(std::string playerUuid, double x, double y, double z,
                                      float yaw, float pitch, bool onGround,
                                      ::world::Dimension dimension) {
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        savePlayerUuid_ = std::move(playerUuid);
    }
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerX_ = x;
        playerY_ = y;
        playerZ_ = z;
        playerYaw_ = yaw;
        playerPitch_ = pitch;
        playerOnGround_ = onGround;
    }
    // Restore the dimension the player last saved in (Java player NBT
    // Dimension tag) and stream that dimension's chunks around them.
    {
        playerDimension_ = dimension;
        serverWorld_ = worldFor(dimension);
        chunkManager_ = chunkManagerFor(dimension);
        requestChunksAroundPlayer(x, z, lastViewDistance_);
    }
    // Java reloads the EnderDragonFight with the End dimension; on a fresh
    // join into the End, spawn the dragon/crystals and boss bar unless the
    // exit portal already exists (fight won).
    if (dimension == ::world::Dimension::End) ensureEndDragonFight();
}

void IntegratedServer::loadSavedInventory(const ::world::SavedPlayerPosition& saved) {
    std::lock_guard<std::mutex> lock(inventoryMutex_);
    for (const ::world::SavedInventoryItem& item : saved.inventory) {
        if (item.slot < 0 || item.slot >= inventory::PlayerInventory::SLOT_COUNT ||
            item.count <= 0) continue;
        int itemId = item.itemId;
        if (!inventory::ItemRegistry::byId(itemId) && !item.identifier.empty()) {
            if (const auto* def = inventory::ItemRegistry::byIdentifier(item.identifier)) {
                itemId = def->id;
            }
        }
        if (!inventory::ItemRegistry::byId(itemId)) continue;
        playerInventory_.setSlotByIndex(item.slot, inventory::ItemStack(itemId, item.count));
    }
    playerInventory_.setSelectedSlot(
        std::clamp(saved.selectedSlot, 0, inventory::PlayerInventory::HOTBAR_SIZE - 1));
}

void IntegratedServer::savePersistedEntities() {
    std::shared_ptr<::world::WorldSaveHandler> handler;
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        handler = saveHandler_;
    }
    if (!handler) return;
    for (const auto dimension : {
            ::world::Dimension::Overworld, ::world::Dimension::Nether,
            ::world::Dimension::End}) {
        std::vector<::world::SavedEntity> entities;
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            for (const auto& [id, animal] : animals_) {
                if (!animal || animal->isDead() ||
                    animal->getDimension() != dimension) continue;
                const auto* type = animal->getType();
                if (!type || type->identifier.empty()) continue;
                ::world::SavedEntity saved;
                saved.id = id;
                saved.identifier = type->identifier;
                saved.x = animal->getX();
                saved.y = animal->getY();
                saved.z = animal->getZ();
                saved.yaw = animal->getYaw();
                saved.pitch = animal->getPitch();
                saved.health = animal->getHealth();
                saved.onGround = animal->isOnGround();
                entities.push_back(std::move(saved));
            }
        }
        {
            std::lock_guard<std::mutex> lock(droppedItemsMutex_);
            for (const auto& entry : droppedItems_) {
                if (!entry.item || entry.dimension != dimension) continue;
                ::world::SavedEntity saved;
                saved.id = entry.item->getId();
                saved.identifier = "minecraft:item";
                saved.item = true;
                saved.itemId = entry.item->getItemId();
                saved.count = entry.item->getCount();
                if (const auto* def = inventory::ItemRegistry::byId(saved.itemId)) {
                    saved.itemIdentifier = def->identifier;
                }
                saved.x = entry.item->getX();
                saved.y = entry.item->getY();
                saved.z = entry.item->getZ();
                saved.yaw = entry.item->getYaw();
                saved.pitch = entry.item->getPitch();
                saved.onGround = entry.item->isOnGround();
                entities.push_back(std::move(saved));
            }
        }
        handler->saveEntities(dimension, entities);
    }
}

void IntegratedServer::loadPersistedEntities() {
    if (entitiesLoaded_) return;
    entitiesLoaded_ = true;
    std::shared_ptr<::world::WorldSaveHandler> handler;
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        handler = saveHandler_;
    }
    if (!handler) return;

    double px = 0.0, pz = 0.0;
    ::world::Dimension playerDim;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; pz = playerZ_;
        playerDim = playerDimension_;
    }
    // Java only sends entity spawn packets for entities near the player;
    // 10 chunks matches the client's passive-animal spawn radius.
    constexpr double spawnRadiusSquared = 160.0 * 160.0;
    std::vector<std::shared_ptr<::network::packet::s2c::play::EntitySpawnS2CPacket>> animalPackets;
    std::vector<std::shared_ptr<::network::packet::s2c::play::DroppedItemSpawnS2CPacket>> itemPackets;

    for (const auto dimension : {
            ::world::Dimension::Overworld, ::world::Dimension::Nether,
            ::world::Dimension::End}) {
        for (const ::world::SavedEntity& saved : handler->loadEntities(dimension)) {
            const double dx = saved.x - px, dz = saved.z - pz;
            const bool nearPlayer = dimension == playerDim &&
                dx * dx + dz * dz <= spawnRadiusSquared;
            if (saved.item) {
                int itemId = saved.itemId;
                if (!inventory::ItemRegistry::byId(itemId) &&
                    !saved.itemIdentifier.empty()) {
                    if (const auto* def =
                            inventory::ItemRegistry::byIdentifier(saved.itemIdentifier)) {
                        itemId = def->id;
                    }
                }
                if (itemId <= 0) continue;
                auto item = std::make_shared<entity::ItemEntity>(
                    saved.id, itemId, saved.count, saved.x, saved.y, saved.z);
                item->setPosition(saved.x, saved.y, saved.z, saved.yaw, saved.pitch);
                {
                    std::lock_guard<std::mutex> lock(droppedItemsMutex_);
                    droppedItems_.push_back({item, dimension});
                }
                if (nearPlayer) {
                    auto packet = std::make_shared<
                        ::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
                    packet->entityId = saved.id;
                    packet->itemId = itemId;
                    packet->count = saved.count;
                    packet->x = saved.x; packet->y = saved.y; packet->z = saved.z;
                    packet->dimension = static_cast<int>(dimension);
                    itemPackets.push_back(std::move(packet));
                }
                continue;
            }
            const int typeId = ::entity::EntityTypes::idForIdentifier(saved.identifier);
            if (typeId < 0) continue;
            auto animal = std::make_shared<entity::PassiveAnimalEntity>(
                typeId, saved.id, saved.x, saved.y, saved.z);
            animal->setDimension(dimension);
            animal->setPosition(saved.x, saved.y, saved.z, saved.yaw, saved.pitch);
            if (saved.health >= 0.0f) animal->setHealth(saved.health);
            {
                std::lock_guard<std::mutex> lock(animalsMutex_);
                animals_.emplace(saved.id, std::move(animal));
            }
            if (nearPlayer) {
                auto packet = std::make_shared<
                    ::network::packet::s2c::play::EntitySpawnS2CPacket>();
                packet->id = saved.id;
                packet->x = saved.x; packet->y = saved.y; packet->z = saved.z;
                packet->entityData = typeId;
                packet->dimension = static_cast<int>(dimension);
                animalPackets.push_back(std::move(packet));
            }
        }
    }
    if (!animalPackets.empty() || !itemPackets.empty()) {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            for (const auto& packet : animalPackets) networkHandler_->sendPacket(packet);
            for (const auto& packet : itemPackets) networkHandler_->sendPacket(packet);
        }
    }
    // A restored dragon continues its fight: boss bar re-add happens in
    // ensureEndDragonFight when the player enters the End.
}

void IntegratedServer::saveBasicData() {
    if (!saveHandler_) return;
    bool success = true;
    // Persist dirty chunks for every loaded dimension — each dimension has
    // its own region directory (Java DIM-1 layout for the Nether).
    for (const auto& [world, dimension] : {
            std::pair<world::ServerWorld*, ::world::Dimension>{overworldWorld_.get(), ::world::Dimension::Overworld},
            std::pair<world::ServerWorld*, ::world::Dimension>{netherWorld_.get(), ::world::Dimension::Nether},
            std::pair<world::ServerWorld*, ::world::Dimension>{endWorld_.get(), ::world::Dimension::End}}) {
        if (!world) continue;
        const auto dirtySnapshots = world->createDirtySnapshots();
        for (const auto& dirty : dirtySnapshots) {
            if (saveHandler_->saveChunks(dirty.snapshot, 0, dimension)) {
                world->acknowledgeSavedChunks(dirty.chunkVersions);
            } else {
                success = false;
            }
        }
    }

    ::world::SavedPlayerPosition player;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        player.x = playerX_;
        player.y = playerY_;
        player.z = playerZ_;
        player.yaw = playerYaw_;
        player.pitch = playerPitch_;
        player.onGround = playerOnGround_;
        player.dimension = ::world::dimensionNbtId(playerDimension_);
    }
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        player.selectedSlot = playerInventory_.getSelectedSlot();
        for (int slot = 0; slot < inventory::PlayerInventory::SLOT_COUNT; ++slot) {
            const inventory::ItemStack& stack = playerInventory_.getSlotByIndex(slot);
            if (stack.isEmpty()) continue;
            ::world::SavedInventoryItem item;
            item.slot = slot;
            item.itemId = stack.item;
            item.count = stack.count;
            if (const auto* def = inventory::ItemRegistry::byId(stack.item)) {
                item.identifier = def->identifier;
            }
            player.inventory.push_back(item);
        }
    }
    // /gamemode updates the handler's gameModeId but never saveGameMode_ —
    // sync it here so level.dat records the mode the player actually has
    // (Java persists GameType in level.dat).
    if (networkHandler_) {
        static const char* const kModeNames[] = {
            "survival", "creative", "adventure", "spectator"};
        const int id = networkHandler_->gameModeId();
        if (id >= 0 && id <= 3) saveGameMode_ = kModeNames[id];
    }
    success = saveHandler_->saveWorld(worldSeed_, saveGameMode_, saveLevelName_,
        saveSpawnX_, saveSpawnY_, saveSpawnZ_) && success;
    // Persist every live entity per dimension (Java entities/ region
    // files), alongside the chunk and player data.
    savePersistedEntities();
    if (!savePlayerUuid_.empty()) {
        success = saveHandler_->savePlayerData(savePlayerUuid_, player) && success;
    }
    if (!success) ::util::Logger::error("Server", "IntegratedServer: autosave failed");
}

void IntegratedServer::advanceAnimalsToNow() {
    // Passive animals only live in the Overworld; while the player is in
    // another dimension they stay frozen (Java keeps simulating them, but
    // they are outside the ticking area anyway).
    if (playerDimension_ != ::world::Dimension::Overworld) return;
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
    constexpr double activeEntityRadiusSquared = 128.0 * 128.0;
    // Entities only simulate within a 2-chunk radius of the player, matching
    // Minecraft's ticking-distance behavior and keeping idle entities cheap.
    constexpr int tickChunkRadius = 2;
    for (auto animal = animals_.begin(); animal != animals_.end();) {
        // Entities in other dimensions neither tick nor despawn — only the
        // player's current dimension is simulated (Java ticks per-player).
        if (animal->second->getDimension() != playerDimension_) {
            ++animal;
            continue;
        }
        const double dx = animal->second->getX() - playerX;
        const double dz = animal->second->getZ() - playerZ;
        if (animal->second->isDead() || dx * dx + dz * dz > activeEntityRadiusSquared) {
            if (animal->second->isDead() &&
                animal->second->getDimension() == ::world::Dimension::End) {
                const auto* type = animal->second->getType();
                if (type && type->identifier == "minecraft:ender_dragon") {
                    dragonFight_.erase(animal->first);
                    sendDragonBossBarRemove();   // EnderDragonFight.bossEvent end
                    generateEndExitPortal();   // EnderDragonFight.dragonKilled
                    generateEndGateway();      // -> generateNewEndGateway
                }
            }
            pendingEntityDespawns_.push_back(animal->first);
            animal = animals_.erase(animal);
        } else {
            ++animal;
        }
    }
    entity::ai::AiContext animalContext;
    animalContext.collides = [this](const Math::Box& box) {
        return serverWorld_ && serverWorld_->collides(box);
    };
    animalContext.getBlockId = [this](int x, int y, int z) -> std::uint16_t {
        return serverWorld_ ? serverWorld_->getBlock(x, y, z)
                            : static_cast<std::uint16_t>(block::BlockId::AIR);
    };
    animalContext.setBlockId = [this](int x, int y, int z, std::uint16_t blockId) -> bool {
        if (!serverWorld_ || !serverWorld_->setBlock(x, y, z, blockId)) return false;
        sendBlockUpdate(x, y, z, blockId, playerDimension_);
        return true;
    };
    animalContext.nearestPlayer = [this, playerX, playerZ]() -> std::optional<Math::Vec3d> {
        double y = 0.0;
        {
            std::lock_guard<std::mutex> playerLock(playerStateMutex_);
            y = playerY_;
        }
        return Math::Vec3d(playerX, y, playerZ);
    };
    animalContext.mobGriefing = ::server::command::GameRule::getBool("mobGriefing", true);
    animalContext.getSlipperiness = [this](const Math::Box& box) -> float {
        if (!serverWorld_) return 0.6f;
        const double centerX = (box.x1 + box.x2) * 0.5;
        const double centerZ = (box.z1 + box.z2) * 0.5;
        const int blockY = static_cast<int>(std::floor(box.y1)) - 1;
        return block::Blocks::fromRawId(serverWorld_->getBlock(
            static_cast<int>(std::floor(centerX)), blockY,
            static_cast<int>(std::floor(centerZ)))).slipperiness;
    };
    for (int tick = 0; tick < ticks; ++tick) {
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
            if (type && type->identifier == "minecraft:ender_crystal") continue;
            const bool isDragon = type &&
                type->identifier == "minecraft:ender_dragon" &&
                animal->getDimension() == ::world::Dimension::End;
            // The dragon always ticks while the player is in the End —
            // it orbits the origin far from the (100,0) arrival point.
            if (!isDragon &&
                (std::abs(animalChunkX - playerChunkX) > tickChunkRadius ||
                 std::abs(animalChunkZ - playerChunkZ) > tickChunkRadius)) continue;
            if (isDragon) {
                tickEnderDragon(entityId, *animal);
                continue;
            }
            animal->tickWithCollision(animalContext.collides, animalContext);
        }
    }
}

void IntegratedServer::animalLoop() {
    int chunkResyncCounter = 0;
    while (animalThreadRunning_) {
        advanceAnimalsToNow();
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
            // Fluid flow / reactions mutate world blocks without going
            // through the interact handlers — sync every change to the
            // client as block updates (Java sends chunk-section deltas).
            for (const auto& change : world->drainBlockChanges()) {
                sendBlockUpdate(change.x, change.y, change.z, change.block, dimension);
            }
        }
        tickPortalTravel();
        tickUsingItem();
        tickPlayerVitals();
        tickDroppedItems();
        tickMobSpawners();
        broadcastAnimalPositions();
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
            const bool isDragon = type &&
                type->identifier == "minecraft:ender_dragon";
            const int animalChunkX = static_cast<int>(std::floor(animal->getX() / 16.0));
            const int animalChunkZ = static_cast<int>(std::floor(animal->getZ() / 16.0));
            // The dragon orbits ~100 blocks from the End arrival point;
            // broadcast it across the whole island like Java's boss.
            const int radius = isDragon ? 8 : broadcastChunkRadius;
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
            packets.push_back(std::move(packet));
        }
    }
    std::deque<int> despawnIds;
    {
        std::lock_guard<std::mutex> animalsLock(animalsMutex_);
        despawnIds.swap(pendingEntityDespawns_);
    }
    // Dropped items reuse EntityPositionS2CPacket with ids >= kDroppedItemIdBase.
    // Only items in the player's current dimension are broadcast.
    {
        std::lock_guard<std::mutex> itemsLock(droppedItemsMutex_);
        for (const auto& entry : droppedItems_) {
            if (entry.dimension != playerDimension_) continue;
            const auto& item = entry.item;
            const int itemChunkX = static_cast<int>(std::floor(item->getX() / 16.0));
            const int itemChunkZ = static_cast<int>(std::floor(item->getZ() / 16.0));
            if (std::abs(itemChunkX - playerChunkX) > broadcastChunkRadius ||
                std::abs(itemChunkZ - playerChunkZ) > broadcastChunkRadius) continue;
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
    if (packets.empty() && despawnIds.empty()) return;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (!networkHandler_) return;
    for (const auto& packet : packets) {
        networkHandler_->sendPacket(packet);
    }
    for (const int entityId : despawnIds) {
        auto despawn = std::make_shared<::network::packet::s2c::play::EntityDespawnS2CPacket>();
        despawn->entityId = entityId;
        networkHandler_->sendPacket(despawn);
    }
}

void IntegratedServer::dropItemStack(int itemId, int count, double x, double y, double z) {
    if (!networkHandler_ || itemId <= 0 || count <= 0) return;
    if (!inventory::ItemRegistry::byId(itemId)) return;
    std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<double> jitter(-0.25, 0.25);
    std::uniform_real_distribution<double> toss(-0.05, 0.05);

    auto item = std::make_shared<entity::ItemEntity>(
        nextDroppedItemId_++, itemId, count,
        x + jitter(rng), y, z + jitter(rng));
    item->setVelocity(toss(rng), 0.2, toss(rng));
    // Java ItemEntity.spawn: fresh drops can't be picked up for 10 ticks.
    item->setPickupDelay(10);
    {
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        droppedItems_.push_back({item, playerDimension_});
    }
    auto packet = std::make_shared<::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
    packet->entityId = item->getId();
    packet->itemId = itemId;
    packet->count = count;
    packet->x = item->getX();
    packet->y = item->getY();
    packet->z = item->getZ();
    packet->dimension = static_cast<int>(playerDimension_);
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}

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

void IntegratedServer::dropBlockLoot(std::uint16_t blockState, double x, double y, double z) {
    const auto& def = block::Blocks::fromRawId(blockState);
    if (def.name.empty() || def.name == "minecraft:air") return;
    std::string shortName = def.name.substr(def.name.find(':') + 1);
    auto drops = ::world::LootTables::rollForBlock(def.name);
    if (drops.empty() && !::world::LootTables::hasTable("blocks/" + shortName)) {
        // No loot table authored: blocks drop themselves like Java's default
        // loot table ( LootTable.EMPTY is only for special blocks).
        for (const auto& itemDef : inventory::ItemRegistry::all()) {
            if (itemDef.block == def.name) {
                drops.push_back({itemDef.id, 1});
                break;
            }
        }
    }
    for (const auto& drop : drops) {
        dropItemStack(drop.itemId, drop.count, x, y, z);
    }
}

void IntegratedServer::dropEntityLoot(const std::string& entityName, double x, double y, double z) {
    for (const auto& drop : ::world::LootTables::rollForEntity(entityName)) {
        dropItemStack(drop.itemId, drop.count, x, y, z);
    }
}

bool IntegratedServer::tryPickupDroppedItem(entity::ItemEntity& item) {
    // Java ItemEntity.playerTouch: requires pickupDelay == 0 and the player
    // bounding box intersecting the item's 0.25x0.25 box.
    if (!item.canPickup()) return false;
    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        py = playerY_;
        pz = playerZ_;
    }
    // Item box: 0.25 half 0.125 centered on (x, y, z). Player box: 0.6 wide,
    // 1.8 tall, feet at py.
    constexpr double itemHalf = 0.125;
    constexpr double playerHalf = 0.3;
    const bool overlap =
        std::abs(item.getX() - px) < playerHalf + itemHalf &&
        std::abs(item.getZ() - pz) < playerHalf + itemHalf &&
        item.getY() + itemHalf > py && item.getY() - itemHalf < py + 1.8;
    if (!overlap) return false;

    std::lock_guard<std::mutex> invLock(inventoryMutex_);
    int remaining = item.getCount();
    // Merge into existing stacks first (Java ItemStack.combine-like behavior).
    for (int slot = 0; slot < inventory::PlayerInventory::MAIN_SIZE && remaining > 0; ++slot) {
        inventory::ItemStack& stack = playerInventory_.main[slot];
        if (stack.item != item.getItemId() || stack.isEmpty()) continue;
        const int room = stack.getMaxCount() - stack.count;
        if (room <= 0) continue;
        const int moved = std::min(room, remaining);
        stack.count += moved;
        remaining -= moved;
    }
    for (int slot = 0; slot < inventory::PlayerInventory::MAIN_SIZE && remaining > 0; ++slot) {
        inventory::ItemStack& stack = playerInventory_.main[slot];
        if (!stack.isEmpty()) continue;
        const int moved = std::min(stack.getMaxCount(), remaining);
        stack = inventory::ItemStack(item.getItemId(), moved);
        remaining -= moved;
    }
    if (remaining == item.getCount()) return false; // inventory full / no room
    item.setCount(remaining);
    return remaining <= 0;
}

void IntegratedServer::tickDroppedItems() {
    std::vector<int> despawnIds;
    std::vector<std::shared_ptr<::network::Packet>> itemUpdates;
    bool inventoryChanged = false;
    auto queueItemUpdate = [&](entity::ItemEntity& item, ::world::Dimension dim) {
        // Resend the spawn packet so clients refresh count/position — the
        // client dedupes by entity id and updates the existing entry.
        auto packet = std::make_shared<::network::packet::s2c::play::DroppedItemSpawnS2CPacket>();
        packet->entityId = item.getId();
        packet->itemId = item.getItemId();
        packet->count = item.getCount();
        packet->x = item.getX();
        packet->y = item.getY();
        packet->z = item.getZ();
        packet->dimension = static_cast<int>(dim);
        itemUpdates.push_back(std::move(packet));
    };
    {
        std::lock_guard<std::mutex> lock(droppedItemsMutex_);
        for (auto it = droppedItems_.begin(); it != droppedItems_.end();) {
            entity::ItemEntity& item = *it->item;
            // Java: item entities only interact with players in their own
            // dimension; others keep simulating in their home world.
            world::ServerWorld* itemWorld = worldFor(it->dimension);
            const bool playerHere = it->dimension == playerDimension_;
            item.setItemAge(item.getItemAge() + 1);
            // Java: ItemEntity discards after 6000 ticks (5 minutes).
            if (item.getItemAge() > 6000) {
                despawnIds.push_back(item.getId());
                it = droppedItems_.erase(it);
                continue;
            }
            const int countBefore = item.getCount();
            if (playerHere && !item.isEnderEye() && tryPickupDroppedItem(item)) {
                despawnIds.push_back(item.getId());
                it = droppedItems_.erase(it);
                inventoryChanged = true;
                continue;
            }
            if (item.getCount() != countBefore) {
                inventoryChanged = true;
                if (item.getCount() > 0) queueItemUpdate(item, it->dimension);
            }
            if (item.getCount() <= 0) {
                despawnIds.push_back(item.getId());
                it = droppedItems_.erase(it);
                continue;
            }

            // Eye of Ender: homing flight, no collision/pickup; on expiry
            // it drops as a normal item (4/5) or shatters (1/5) — Java.
            if (item.isEnderEye()) {
                const auto eyeResult = item.tickEnderEye();
                if (eyeResult == entity::ItemEntity::EyeTickResult::Shatter) {
                    despawnIds.push_back(item.getId());
                    it = droppedItems_.erase(it);
                    continue;
                }
                if (eyeResult == entity::ItemEntity::EyeTickResult::DropItem)
                    item.convertEyeToItem();
                queueItemUpdate(item, it->dimension);
                ++it;
                continue;
            }

            // Java ItemEntity.tick: gravity/drag/axis-separated collision
            // with block-slipperiness ground friction.
            item.tickWithCollision(
                [itemWorld](const Math::Box& box) {
                    return itemWorld && itemWorld->collides(box);
                },
                [itemWorld](const Math::Box& box) -> float {
                    if (!itemWorld) return 0.6f;
                    const int bx = static_cast<int>(std::floor(box.x1));
                    const int by = static_cast<int>(std::floor(box.y1)) - 1;
                    const int bz = static_cast<int>(std::floor(box.z1));
                    if (by < 0 || by >= 256) return 0.6f;
                    return block::Blocks::fromRawId(itemWorld->getBlock(bx, by, bz)).slipperiness;
                });
            ++it;
        }

        // Java ItemEntity.tick merge pass: nearby stacks of the same item
        // combine up to maxCount (smaller into larger), on a 4-tick cadence.
        for (size_t i = 0; i < droppedItems_.size(); ++i) {
            auto& entryA = droppedItems_[i];
            entity::ItemEntity& a = *entryA.item;
            if (a.getCount() <= 0 || a.getItemAge() >= 6000 || a.isEnderEye()) continue;
            if ((a.getItemAge() + a.getId()) % 4 != 0) continue;
            const auto* aDef = inventory::ItemRegistry::byId(a.getItemId());
            if (!aDef) continue;
            for (size_t j = i + 1; j < droppedItems_.size(); ++j) {
                auto& entryB = droppedItems_[j];
                if (entryA.dimension != entryB.dimension) continue;
                entity::ItemEntity& b = *entryB.item;
                if (b.getItemId() != a.getItemId() || b.getCount() <= 0 ||
                    b.isEnderEye()) continue;
                if (b.getItemAge() >= 6000) continue;
                if (a.getCount() >= aDef->maxCount || b.getCount() >= aDef->maxCount) continue;
                const double dx = a.getX() - b.getX();
                const double dy = a.getY() - b.getY();
                const double dz = a.getZ() - b.getZ();
                // Java expands the 0.25 box by 0.5 — centers within ~0.75.
                if (dx * dx + dy * dy + dz * dz > 0.5625) continue;
                // Larger stack absorbs the smaller one.
                entity::ItemEntity* target = a.getCount() >= b.getCount() ? &a : &b;
                entity::ItemEntity* source = target == &a ? &b : &a;
                const int room = aDef->maxCount - target->getCount();
                const int moved = std::min(room, source->getCount());
                target->setCount(target->getCount() + moved);
                source->setCount(source->getCount() - moved);
                queueItemUpdate(*target, entryA.dimension);
            }
        }
        // Sweep stacks emptied by merging.
        for (auto it = droppedItems_.begin(); it != droppedItems_.end();) {
            if (it->item->getCount() <= 0) {
                despawnIds.push_back(it->item->getId());
                it = droppedItems_.erase(it);
            } else {
                ++it;
            }
        }
    }
    if (inventoryChanged) sendInventorySync();
    if (itemUpdates.empty() && despawnIds.empty()) return;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (!networkHandler_) return;
    for (const auto& packet : itemUpdates) {
        networkHandler_->sendPacket(packet);
    }
    for (const int entityId : despawnIds) {
        auto despawn = std::make_shared<::network::packet::s2c::play::EntityDespawnS2CPacket>();
        despawn->entityId = entityId;
        networkHandler_->sendPacket(despawn);
    }
}

void IntegratedServer::requestChunksAroundPlayer(double x, double z, int viewDistance) {
    if (!chunkManager_) return;
    lastViewDistance_ = viewDistance;

    // Calculate player chunk position
    int playerChunkX = static_cast<int>(std::floor(x / 16.0));
    int playerChunkZ = static_cast<int>(std::floor(z / 16.0));

    // Calculate movement direction for chunk prioritization
    double moveDirX = 0.0;
    double moveDirZ = 0.0;
    {
        std::lock_guard<std::mutex> playerLock(playerStateMutex_);
        moveDirX = playerX_ - prevPlayerX_;
        moveDirZ = playerZ_ - prevPlayerZ_;
    }
    const double moveLength = std::sqrt(moveDirX * moveDirX + moveDirZ * moveDirZ);
    if (moveLength > 0.01) {
        moveDirX /= moveLength;
        moveDirZ /= moveLength;
    } else {
        moveDirX = 0.0;
        moveDirZ = 0.0;
    }

    if (std::getenv("JS_CHUNK_DEBUG")) {
        ::util::Logger::debug("ChunkNet",
            "REQ stream dim=" + std::to_string(static_cast<int>(playerDimension_)) +
            " center=" + std::to_string(playerChunkX) + "," + std::to_string(playerChunkZ) +
            " radius=" + std::to_string(viewDistance));
    }

    // Request chunks asynchronously via ServerChunkManager
    // This runs in background thread, preventing client lag
    chunkManager_->requestChunksAroundPlayer(playerChunkX, playerChunkZ, viewDistance, moveDirX, moveDirZ);
}

void IntegratedServer::tickMobSpawners() {
    if (!::server::command::GameRule::getBool("doMobSpawning", true)) return;
    // Scan every 10 ticks; delays are counted in scan units so a
    // 20..80 delay equals Java's 200..800 tick spawnDelay.
    static int scanCounter = 0;
    if (++scanCounter % 10 != 0) return;

    double px = 0.0, py = 0.0, pz = 0.0;
    ::world::Dimension dimension = ::world::Dimension::Overworld;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
        dimension = playerDimension_;
    }
    world::ServerWorld* world = worldFor(dimension);
    if (!world) return;

    // Java MobSpawnerBaseLogic: requiredPlayerRange 16, spawnRange 4,
    // spawnCount 4, maxNearbyEntities 6, delay 200..800 ticks.
    // Stronghold spawners -> silverfish; nether fortress -> zombie pigman.
    const int typeId = entity::EntityTypes::idForIdentifier(
        dimension == ::world::Dimension::Nether ? "minecraft:zombie_pigman"
              : dimension == ::world::Dimension::End ? "minecraft:enderman"
                                                : "minecraft:silverfish");
    if (typeId < 0) return;
    const std::uint16_t spawnerId =
        static_cast<std::uint16_t>(block::Blocks::getId("minecraft:spawner"));
    static Random rng;
    const int dimInt = static_cast<int>(dimension);
    const int pxi = static_cast<int>(std::floor(px));
    const int pyi = static_cast<int>(std::floor(py));
    const int pzi = static_cast<int>(std::floor(pz));

    for (int dy = -16; dy <= 16; ++dy)
        for (int dz = -16; dz <= 16; ++dz)
            for (int dx = -16; dx <= 16; ++dx) {
                const int bx = pxi + dx, by = pyi + dy, bz = pzi + dz;
                // Spherical activation range like Java isPlayerInRange.
                const double ddx = bx + 0.5 - px, ddy = by + 0.5 - py,
                             ddz = bz + 0.5 - pz;
                if (ddx * ddx + ddy * ddy + ddz * ddz > 256.0) continue;
                if (world->getBlock(bx, by, bz) != spawnerId)
                    continue;

                auto key = std::make_tuple(dimInt, bx, by, bz);
                auto it = spawnerDelays_.try_emplace(key, 20 + rng.nextInt(60)).first;
                int& delay = it->second;
                if (delay > 0) { --delay; continue; }

                // Activation: up to 4 spawn attempts.
                for (int i = 0; i < 4; ++i) {
                    int nearby = 0;
                    {
                        std::lock_guard<std::mutex> lock(animalsMutex_);
                        for (const auto& [id, animal] : animals_) {
                            if (!animal || animal->isDead()) continue;
                            if (animal->getTypeId() != typeId) continue;
                            if (animal->getDimension() != dimension) continue;
                            const double ex = animal->getX() - (bx + 0.5);
                            const double ey = animal->getY() - (by + 0.5);
                            const double ez = animal->getZ() - (bz + 0.5);
                            if (ex * ex + ey * ey + ez * ez < 64.0) ++nearby;
                        }
                    }
                    if (nearby >= 6) break;
                    const int sx = bx + rng.nextInt(9) - 4;
                    const int sy = by + rng.nextInt(9) - 4;
                    const int sz = bz + rng.nextInt(9) - 4;
                    const auto solid = [&](int x, int y, int z) {
                        return block::Blocks::fromRawId(world->getBlock(x, y, z)).solid;
                    };
                    if (solid(sx, sy, sz) || solid(sx, sy + 1, sz)) continue;
                    if (world->getBlock(sx, sy - 1, sz) == 0) continue;
                    std::int32_t entityId = 0;
                    {
                        std::lock_guard<std::mutex> lock(animalsMutex_);
                        entityId = 2000000000;
                        while (animals_.find(entityId) != animals_.end()) ++entityId;
                        auto animal = std::make_shared<entity::PassiveAnimalEntity>(
                            typeId, entityId, sx + 0.5, sy, sz + 0.5);
                        animal->setDimension(dimension);
                        animals_.emplace(entityId, std::move(animal));
                    }
                    auto packet = std::make_shared<
                        ::network::packet::s2c::play::EntitySpawnS2CPacket>();
                    packet->id = entityId;
                    packet->x = sx + 0.5;
                    packet->y = sy;
                    packet->z = sz + 0.5;
                    packet->entityData = typeId;
                    packet->dimension = dimInt;
                    {
                        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                        if (networkHandler_) networkHandler_->sendPacket(packet);
                    }
                }
                delay = 20 + rng.nextInt(60);
            }
}

} // namespace server
