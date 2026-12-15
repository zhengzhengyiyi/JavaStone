#include "server/IntegratedServer.h"
#include "server/IntegratedServerInternal.h"
#include "entity/EntityType.h"
#include "entity/HorseEntity.h"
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

IntegratedServer::IntegratedServer() {
    networkHandler_ = std::make_shared<network::ServerPlayNetworkHandler>(
        [this](const ::network::Packet& packet) {
            // Send packet to client via bridge
            // This will be set in connectToNetwork
        }
    );
}


IntegratedServer::~IntegratedServer() {
    const auto teardownStart = std::chrono::steady_clock::now();
    ::util::Logger::info("Server", "teardown: stopping animal thread");
    animalThreadRunning_ = false;
    if (animalThread_.joinable()) animalThread_.join();
    ::util::Logger::info("Server", "teardown: animal thread stopped");
    const auto animalJoinMs = std::chrono::duration_cast<
        std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - teardownStart).count();
    // Stop the autosave thread and flush saves BEFORE destroying the
    // chunk managers/worlds — an in-flight saveBasicData() dereferences
    // ServerWorld->ChunkManager, and resetting them first was a
    // use-after-free SIGSEGV on quit (autosave fired mid-teardown).
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        autosaveRunning_ = false;
    }
    autosaveCondition_.notify_all();
    ::util::Logger::info("Server", "teardown: stopping autosave thread");
    if (autosaveThread_.joinable()) autosaveThread_.join();
    ::util::Logger::info("Server", "teardown: autosave thread stopped");
    const auto autosaveMs = std::chrono::duration_cast<
        std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - teardownStart).count() -
        animalJoinMs;
    ::util::Logger::info("Server", "teardown: saving world data");
    saveBasicData();
    // Java SessionLock.close(): release the world lock after the final save.
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        if (saveHandler_) saveHandler_->releaseSessionLock();
    }
    const auto saveMs = std::chrono::duration_cast<
        std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - teardownStart).count() -
        animalJoinMs - autosaveMs;
    ::util::Logger::info("Server",
        "teardown: animalJoin=" + std::to_string(animalJoinMs) +
        "ms autosave=" + std::to_string(autosaveMs) +
        "ms save=" + std::to_string(saveMs) + "ms");
    overworldChunkManager_.reset();
    netherChunkManager_.reset();
    ::util::Logger::info("Server", "teardown: resetting end chunk manager");
    endChunkManager_.reset();
    ::util::Logger::info("Server", "teardown: end chunk manager stopped");
    const auto managersMs = std::chrono::duration_cast<
        std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - teardownStart).count() -
        animalJoinMs - autosaveMs - saveMs;
    overworldWorld_.reset();
    netherWorld_.reset();
    endWorld_.reset();
    serverWorld_ = nullptr;
    chunkManager_ = nullptr;
    ::util::Logger::info("Server", "teardown: done");
}


void IntegratedServer::initialize(std::int64_t worldSeed,
                                   std::function<const ::world::gen::BiomeDefinition&(int, int)> biomeLookup) {
    // Register all structure pools/registry entries up front, single-threaded,
    // so parallel chunk-gen workers only ever read them.
    ::world::structure::StructureBootstrap::initialize();
    worldSeed_ = worldSeed;
    biomeLookup_ = std::move(biomeLookup);
    playerDimension_ = ::world::Dimension::Overworld;
    {
        std::lock_guard<std::mutex> lock(chestMutex_);
        chests_.clear();
        openChestKey_.reset();
    }
    {
        std::lock_guard<std::mutex> lock(furnaceMutex_);
        furnaces_.clear();
        openFurnaceKey_.reset();
    }
    {
        std::lock_guard<std::mutex> lock(brewingMutex_);
        brewingStands_.clear();
        openBrewingKey_.reset();
    }
    {
        std::lock_guard<std::mutex> lock(redstoneInvMutex_);
        redstoneInvs_.clear();
        openHopperKey_.reset();
    }
    ::world::ChestLoot::clear();
    ::world::clearStructureEntitySpawns();
    // Java loads the recipe datapack inside reloadDataPacks during world
    // load — do the same here so the first craft never pays the parse cost.
    ::world::RecipeManager::preload();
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
            std::vector<::world::SavedEntity> chunkEntities;
            if (saveHandler_->loadChunk(savedChunk, chunkX, chunkZ, dimension,
                                        &chunkEntities)) {
                chunkBlocks = savedChunk.blocks;
                chunkBiomes = savedChunk.biomes;
                world->setChunkData(chunkX, chunkZ, chunkBlocks, chunkBiomes);
                // Vanilla 1.14 stores entities inside the chunk NBT;
                // spawn them with their chunk like Java does.
                spawnImportedChunkEntities(chunkEntities, dimension,
                                            chunkX, chunkZ);
            }
        }
        // Natural spawning is per-dimension like Java's biome spawn
        // entries: passive animals in the Overworld, monsters in the Nether.
        std::vector<entity::PassiveAnimalSpawn> mobSpawns;
        // Java ServerChunkManager.tickChunks: natural spawning is skipped
        // entirely in debug worlds (isDebugWorld guard around the whole
        // spawn-count block).
        if (::server::command::GameRule::getBool("doMobSpawning", true) &&
            !::world::activeIsDebugWorld()) {
            if (dimension == ::world::Dimension::Overworld) {
                mobSpawns = entity::generatePassiveAnimalSpawns(
                    seedForDimension(dimension), chunkX, chunkZ, chunkBlocks,
                    &chunkBiomes);
                // Overworld monsters are NOT baked into chunk generation:
                // Java spawns them via SpawnHelper around players with a
                // light-level check, so they only appear at night or in
                // darkness. trySpawnOverworldHostiles() does that on the
                // animal thread instead.
                // Java VillageGenerator: villagers + iron golems spawn in
                // village chunks (village structure start grid), gated to
                // the same biome whitelist the structure generator uses.
                bool villageBiome = false;
                for (std::uint8_t biomeId : chunkBiomes) {
                    if (::world::structure::isVillageBiomeName(
                            ::world::gen::BiomeRegistry::fromRawId(biomeId).name)) {
                        villageBiome = true;
                        break;
                    }
                }
                if (villageBiome) {
                    auto villageSpawns = entity::generateVillageSpawns(
                        seedForDimension(dimension), chunkX, chunkZ, chunkBlocks);
                    mobSpawns.insert(mobSpawns.end(),
                                     std::make_move_iterator(villageSpawns.begin()),
                                     std::make_move_iterator(villageSpawns.end()));
                }
            } else if (dimension == ::world::Dimension::Nether) {
                mobSpawns = entity::generateNetherMobSpawns(
                    seedForDimension(dimension), chunkX, chunkZ, chunkBlocks,
                    &chunkBiomes);
            } else if (dimension == ::world::Dimension::End) {
                mobSpawns = entity::generateEndMobSpawns(
                    seedForDimension(dimension), chunkX, chunkZ, chunkBlocks);
            }
        }
        for (const auto& spawn : mobSpawns) {
            bool newVillager = false;
            {
                std::lock_guard<std::mutex> lock(animalsMutex_);
                if (animals_.find(spawn.entityId) == animals_.end()) {
                    auto animal = ::entity::EntityTypes::createEntity(
                        spawn.typeId, spawn.entityId, spawn.x, spawn.y, spawn.z);
                    animal->setDimension(dimension);
                    if (spawn.mobSize > 0) animal->setMobSize(spawn.mobSize);
                    // Horse-family variant ("<vint>/<saddled>/<armor>")
                    // is sent to the client on spawn.variant — keep the
                    // server copy in sync so save/load round-trips it.
                    if (!spawn.variant.empty()) {
                        if (auto* horse =
                                dynamic_cast<::entity::HorseEntity*>(
                                    animal.get())) {
                            horse->setVariant(spawn.variant);
                            horse->parseVariantFields();
                        } else {
                            animal->setVariant(spawn.variant);
                        }
                    }
                    animals_.emplace(spawn.entityId, std::move(animal));
                    const auto* type = entity::EntityTypes::byId(spawn.typeId);
                    newVillager = type &&
                        type->identifier == "minecraft:villager";
                }
            }
            // Villagers get their profession/trade state lazily at spawn
            // (Java assigns it via village job sites; unemployed villagers
            // seek an unclaimed POI and claim it for a profession).
            if (newVillager) {
                assignVillagerTradeState(spawn.entityId);
                std::lock_guard<std::mutex> lock(animalsMutex_);
                sendVillagerVariant(spawn.entityId);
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
                if (!spawn.variant.empty()) {
                    auto variantPacket = std::make_shared<
                        ::network::packet::s2c::play::EntityVariantS2CPacket>();
                    variantPacket->entityId = spawn.entityId;
                    variantPacket->variant = spawn.variant;
                    if (networkHandler_) networkHandler_->sendPacket(variantPacket);
                }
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


std::int64_t IntegratedServer::seedForDimension(::world::Dimension dimension) {
    // Custom extension: an explicit Nether seed replaces the shared one;
    // the End always follows the Overworld like vanilla.
    if (dimension == ::world::Dimension::Nether && hasNetherSeed_) return netherSeed_;
    return worldSeed_;
}

world::ServerWorld* IntegratedServer::worldFor(::world::Dimension dimension) {
    return ensureWorld(dimension);
}


world::ServerWorld* IntegratedServer::ensureWorld(::world::Dimension dimension) {
    std::lock_guard<std::mutex> lock(worldsMutex_);
    if (dimension == ::world::Dimension::Nether) {
        if (!netherWorld_) {
            netherWorld_ = std::make_unique<world::ServerWorld>(
                seedForDimension(dimension), dimension);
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
    const ::world::Dimension from = playerDimension_;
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

    // Java method_18783: CHANGED_DIMENSION on every dimension change,
    // plus NETHER_TRAVEL when leaving the Nether for the Overworld.
    if (from != dimension && networkHandler_) {
        server::advancement::TriggerContext ctx = advancementContext();
        ctx.toDimension = ctx.dimension;
        fireAdvancements("changed_dimension", ctx);
        if (from == ::world::Dimension::Overworld &&
            dimension == ::world::Dimension::Nether) {
            // Java stores the pre-division Overworld position; our
            // playerX_/Z here are already Nether-scaled, so recover the
            // Overworld equivalent by multiplying back.
            netherEntryValid_ = true;
            netherEntryX_ = ctx.x * 8.0;
            netherEntryZ_ = ctx.z * 8.0;
        } else if (from == ::world::Dimension::Nether &&
                   dimension == ::world::Dimension::Overworld &&
                   netherEntryValid_) {
            server::advancement::TriggerContext travel = ctx;
            const double dx = ctx.x - netherEntryX_;
            const double dz = ctx.z - netherEntryZ_;
            const double dy = ctx.y - 64.0;
            travel.distanceHorizontal = std::sqrt(dx * dx + dz * dz);
            travel.distance = travel.distanceHorizontal;
            travel.distanceY = std::abs(dy);
            fireAdvancements("nether_travel", travel);
        }
        if (dimension != ::world::Dimension::Nether) netherEntryValid_ = false;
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
    // 160 blocks matches the client's passive-animal spawn/render radius
    // and covers the dragon's orbit around the End origin from the (100,0)
    // arrival point (~130 blocks away).
    constexpr double radiusSquared = 160.0 * 160.0;
    std::vector<std::shared_ptr<::network::Packet>> packets;
    {
        std::lock_guard<std::mutex> animalsLock(animalsMutex_);
        for (const auto& [entityId, animal] : animals_) {
            if (!animal || animal->isDead() || animal->getDimension() != dimension) continue;
            const auto* animalType = animal->getType();
            // Java's dragon/crystals have boss-scale tracking range —
            // always respawn them on dimension entry regardless of distance.
            const bool fightEntity = animalType &&
                (animalType->identifier == "minecraft:ender_dragon" ||
                 animalType->identifier == "minecraft:ender_crystal");
            const double dx = animal->getX() - px;
            const double dz = animal->getZ() - pz;
            if (!fightEntity && dx * dx + dz * dz > radiusSquared) continue;
            auto spawnPacket = std::make_shared<::network::packet::s2c::play::EntitySpawnS2CPacket>();
            spawnPacket->id = entityId;
            spawnPacket->x = animal->getX();
            spawnPacket->y = animal->getY();
            spawnPacket->z = animal->getZ();
            spawnPacket->entityData = animal->getTypeId();
            spawnPacket->dimension = static_cast<int>(dimension);
            if (const auto* crystal =
                    dynamic_cast<const entity::EndCrystalEntity*>(animal.get())) {
                spawnPacket->showBottom = crystal->getShowBottom();
            }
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
    // Push the persisted XP bar once the client can receive it.
    sendExperienceUpdate();
    loadPersistedEntities();
    initPlayerAdvancements();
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
    sendExperienceUpdate();
    initPlayerAdvancements();
}


void IntegratedServer::configureAutosave(std::shared_ptr<::world::WorldSaveHandler> saveHandler,
                                          std::string playerUuid, std::string gameMode,
                                          std::string levelName, int spawnX, int spawnY, int spawnZ,
                                          int difficulty,
                                          const ::world::SavedWorldMetadata* worldMeta) {
    difficulty_.store(std::clamp(difficulty, 0, 3));
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        saveHandler_ = std::move(saveHandler);
        savePlayerUuid_ = std::move(playerUuid);
        advancementWorldDir_ = saveHandler_->worldDirectory();
        advancementPlayerUuid_ = savePlayerUuid_;
        saveGameMode_ = std::move(gameMode);
        saveLevelName_ = std::move(levelName);
        saveSpawnX_ = spawnX;
        saveSpawnY_ = spawnY;
        saveSpawnZ_ = spawnZ;
        if (autosaveRunning_ || !saveHandler_) return;
        autosaveRunning_ = true;
    }
    // Java LevelStorageAccess creation: take the session lock for the
    // world directory (released in the destructor).
    if (saveHandler_) saveHandler_->writeSessionLock();
    // Java LevelProperties: restore the mutable world state level.dat
    // carries — world age/day time, weather and the gamerule set. Rules are
    // per-world in Java; reset first so values never leak between worlds.
    if (worldMeta) {
        hasNetherSeed_ = worldMeta->netherSeed.has_value();
        netherSeed_ = worldMeta->netherSeed.value_or(worldSeed_);
        worldAgeTicks_.store(worldMeta->worldAge);
        overworldTimeOfDay_.store(worldMeta->dayTime);
        weatherRaining_ = worldMeta->raining;
        weatherThundering_ = worldMeta->thundering;
        weatherClearTick_ = worldMeta->clearWeatherTime > 0
            ? worldMeta->worldAge + worldMeta->clearWeatherTime
            : -1;
        difficultyLocked_.store(worldMeta->difficultyLocked);
        ::server::command::GameRule::loadAll(worldMeta->gameRules);
    } else {
        hasNetherSeed_ = false;
        netherSeed_ = worldSeed_;
        ::server::command::GameRule::resetToDefaults();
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
            if (autosaveEnabled_.load()) saveBasicData();
            lock.lock();
        }
    });
}


void IntegratedServer::configureHandlerCallbacks() {
    networkHandler_->setGameModeId(saveGameMode_ == "creative" ? 1 : saveGameMode_ == "adventure" ? 2 :
                                   saveGameMode_ == "spectator" ? 3 : 0);
    // Java ServerItemCooldownManager.onCooldownUpdate: every set/expiry
    // pushes CooldownUpdateS2CPacket(item, durationTicks); 0 clears.
    cooldownManager_.setSendCallback([this](int itemId, int durationTicks) {
        if (!networkHandler_) return;
        auto packet = std::make_shared<
            ::network::packet::s2c::play::CooldownUpdateS2CPacket>();
        packet->itemId = itemId;
        packet->cooldown = durationTicks;
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(packet);
    });
    // Java ServerPlayNetworkHandler.onPlayerAbilities.
    networkHandler_->setAbilitiesCallback(
        [this](bool flying) { onUpdatePlayerAbilities(flying); });
    // Java PlayerManager.onPlayerConnect -> sendAbilitiesUpdate: the
    // client needs abilities (flying/allowFlying/speeds) from join.
    // applyGameModeAbilities derives the flags from the gamemode and
    // pushes PlayerAbilitiesS2CPacket itself.
    applyGameModeAbilities(networkHandler_->gameModeId());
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
        {
            std::lock_guard<std::mutex> lock(inventoryMutex_);
            playerInventory_.setSelectedSlot(selectedSlot);
        }
        // Weapon swap restarts the attack-charge meter (matches the
        // client's noteAttack on UpdateSelectedSlotC2SPacket): the first
        // hit after a swap is uncharged.
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            lastAttackTime_ = std::chrono::steady_clock::now();
            hasAttacked_ = true;
        }
    });
    networkHandler_->setInventorySlotCallback([this](int slot, const inventory::ItemStack& stack) {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        playerInventory_.setSlotByIndex(slot, stack);
    });
    networkHandler_->setChestSlotCallback([this](int slot, const inventory::ItemStack& stack) {
        handleSetChestSlot(slot, stack);
    });
    networkHandler_->setCraftingSlotCallback([this](int slot, const inventory::ItemStack& stack) {
        handleSetCraftingSlot(slot, stack);
    });
    networkHandler_->setCraftResultCallback([this](const inventory::ItemStack& carried,
                                                  const std::string& recipeId) {
        handleCraftResult(carried, recipeId);
    });
    networkHandler_->setClickWindowCallback(
        [this](int syncId, int slot, int button, int actionType) {
            handleClickWindow(syncId, slot, button, actionType);
        });
    networkHandler_->setCloseContainerCallback([this]() {
        handleCloseContainer();
    });
    networkHandler_->setDropItemStackCallback([this](const auto& stack) {
        handleDropItemStack(stack);
    });
    networkHandler_->setRenameItemCallback([this](const std::string& name) {
        handleRenameItem(name);
    });
    networkHandler_->setEntityAttackCallback([this](int entityId) {
        return handleAnimalAttack(entityId);
    });
    networkHandler_->setEntityInteractCallback(
        [this](int entityId, int hand, int type) {
            handleEntityInteract(entityId, hand, type);
        });
    networkHandler_->setMerchantTradeCallback([this](int entityId, int offerIndex) {
        handleMerchantTrade(entityId, offerIndex);
    });
    networkHandler_->setSetEnchantingSlotCallback(
        [this](int slot, const inventory::ItemStack& stack) {
            handleSetEnchantingSlot(slot, stack);
        });
    networkHandler_->setEnchantItemCallback([this](int buttonIndex) {
        handleEnchantItem(buttonIndex);
    });
    networkHandler_->setBookUpdateCallback(
        [this](const inventory::ItemStack& book, bool signedBook, int hand,
               const std::string& playerName) {
            handleBookUpdate(book, signedBook, hand, playerName);
        });
    networkHandler_->setRespawnCallback([this]() {
        respawnPlayer();
    });
    // Java ServerPlayNetworkHandler START_FALL_FLYING -> flag 7 request.
    // initAi() re-validates every tick, but gate the initial set on the
    // same usable-elytra check so a forged packet can't glide bare-handed.
    networkHandler_->setFallFlyingCallback([this]() {
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            if (playerOnGround_) return;
        }
        bool usable = false;
        const auto* elytraDef =
            inventory::ItemRegistry::byIdentifier("minecraft:elytra");
        {
            std::lock_guard<std::mutex> lock(inventoryMutex_);
            const auto& chest = playerInventory_.armor[1];
            if (elytraDef && !chest.isEmpty() && chest.item == elytraDef->id) {
                usable = chest.damage <
                    inventory::itemMaxDamage(chest.item) - 1;
            }
        }
        if (!usable) return;
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerFallFlying_ = true;
    });
    // Java LivingEntity.travel FLY_INTO_WALL: the client reports the
    // horizontal-collision damage it computed (the server never runs
    // player travel()). Validate the glide flag and clamp the amount —
    // vanilla caps out around ~30 at max elytra speed.
    networkHandler_->setElytraWallHitCallback([this](float damage) {
        if (damage <= 0.0f) return;
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (!playerFallFlying_) return;
        damagePlayerLocked(std::min(damage, 100.0f), true, true,
                           PlayerDamageKind::kGeneric);
    });
    networkHandler_->setTeleportConfirmCallback([this](std::int32_t teleportId) {
        // Java handleAcceptTeleportPacket: only the awaited id clears the gate.
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (awaitingTeleportId_ == teleportId) awaitingTeleportId_ = -1;
    });
    // Java ServerPlayNetworkHandler.onAdvancementTab.
    networkHandler_->setAdvancementTabCallback(
        [this](bool openedTab, const std::string& tabId) {
            std::lock_guard<std::recursive_mutex> lock(advancementsMutex_);
            advancements_.onTabPacket(openedTab, tabId, *networkHandler_);
        });
    // /gamemode only changed the handler's gameModeId before — damage,
    // block-break and fall checks all read saveGameMode_, so a
    // survival player stayed "creative" to the server (no explosion
    // damage, no knockback gating). Keep it in sync live.
    networkHandler_->setGameModeChangedCallback([this](int id) {
        static const char* const kModeNames[] = {
            "survival", "creative", "adventure", "spectator"};
        if (id >= 0 && id <= 3) {
            saveGameMode_ = kModeNames[id];
            // Java ServerPlayerEntity.setGameMode -> interactionManager.
            // setGameMode -> GameMode.setAbilities + sendAbilitiesUpdate.
            applyGameModeAbilities(id);
        }
    });
    // Java ServerPlayNetworkHandler.onVehicleMove / onBoatPaddleState /
    // onPlayerInput — riding packets route to the vehicle, not the
    // player position handler.
    networkHandler_->setVehicleMoveCallback(
        [this](double x, double y, double z, float yaw, float pitch) {
            handleVehicleMove(x, y, z, yaw, pitch);
        });
    networkHandler_->setBoatPaddleCallback(
        [this](bool left, bool right) { handleBoatPaddleState(left, right); });
    networkHandler_->setPlayerInputCallback(
        [this](float sideways, float forward, bool jumping, bool sneaking) {
            handlePlayerInput(sideways, forward, jumping, sneaking);
        });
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

} // namespace server
