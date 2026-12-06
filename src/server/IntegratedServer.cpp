#include "server/IntegratedServer.h"
#include "entity/EntityType.h"
#include "util/text/TextPackage.h"
#include "entity/EndCrystalEntity.h"
#include "entity/FireballEntity.h"
#include "enchantment/Enchantment.h"
#include "item/Item.h"
#include "item/FoodItem.h"
#include "util/Logger.h"
#include "server/command/LocateCommand.h"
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
#include <iostream>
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
    ::world::ChestLoot::clear();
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
                        worldSeed_, chunkX, chunkZ, chunkBlocks);
                    mobSpawns.insert(mobSpawns.end(),
                                     std::make_move_iterator(villageSpawns.begin()),
                                     std::make_move_iterator(villageSpawns.end()));
                }
            } else if (dimension == ::world::Dimension::Nether) {
                mobSpawns = entity::generateNetherMobSpawns(
                    worldSeed_, chunkX, chunkZ, chunkBlocks);
            } else if (dimension == ::world::Dimension::End) {
                mobSpawns = entity::generateEndMobSpawns(
                    worldSeed_, chunkX, chunkZ, chunkBlocks);
            }
        }
        for (const auto& spawn : mobSpawns) {
            bool newVillager = false;
            {
                std::lock_guard<std::mutex> lock(animalsMutex_);
                if (animals_.find(spawn.entityId) == animals_.end()) {
                    auto animal = std::make_shared<entity::PassiveAnimalEntity>(
                        spawn.typeId, spawn.entityId, spawn.x, spawn.y, spawn.z);
                    animal->setDimension(dimension);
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

// Villager-trade inventory helpers: Java MerchantScreen pulls buy items
// from anywhere in the player inventory and delivers the sell stack.
// Only the 36 main slots participate (armor/offhand excluded, matching
// Java's tradeable inventory).
int countInventoryItem(const inventory::PlayerInventory& inv, int itemId) {
    int total = 0;
    for (const auto& stack : inv.main)
        if (!stack.isEmpty() && stack.item == itemId) total += stack.count;
    return total;
}

bool removeInventoryItem(inventory::PlayerInventory& inv, int itemId, int count) {
    if (countInventoryItem(inv, itemId) < count) return false;
    int remaining = count;
    for (auto& stack : inv.main) {
        if (stack.isEmpty() || stack.item != itemId) continue;
        const int take = std::min(stack.count, remaining);
        stack.count -= take;
        remaining -= take;
        if (stack.count <= 0) stack = inventory::ItemStack{};
        if (remaining <= 0) break;
    }
    return true;
}

void addInventoryItem(inventory::PlayerInventory& inv, int itemId, int count) {
    const int maxStack = inventory::ItemRegistry::byId(itemId)
        ? inventory::ItemRegistry::byId(itemId)->maxCount : 64;
    // Merge into existing stacks first (Java ItemEntity merge behavior).
    for (auto& stack : inv.main) {
        if (count <= 0) break;
        if (stack.isEmpty() || stack.item != itemId || stack.count >= maxStack)
            continue;
        const int space = maxStack - stack.count;
        const int add = std::min(space, count);
        stack.count += add;
        count -= add;
    }
    for (auto& stack : inv.main) {
        if (count <= 0) break;
        if (!stack.isEmpty()) continue;
        const int add = std::min(maxStack, count);
        stack = inventory::ItemStack(itemId, add);
        count -= add;
    }
}

// Java spawns villagers unemployed; the brain's WORK activity walks them
// to an unclaimed job-site POI and claims it (claimJobSite assigns the
// profession). ~10% roll nitwit at spawn like Java's unemployed share —
// nitwits never claim sites. Seeded by entity id for determinism.
village::VillagerProfession rollVillagerProfession(int entityId) {
    std::mt19937 rng(static_cast<std::uint32_t>(entityId) * 2654435761u +
                     0x9e3779b9u);
    std::uniform_int_distribution<int> roll(0, 99);
    if (roll(rng) < 10) return village::VillagerProfession::Nitwit;
    return village::VillagerProfession::None;
}

// Java MobEntity.experiencePoints: HostileEntity drops 5, BlazeEntity 10,
// GhastEntity 5, WitchEntity 5; passive mobs drop none.
float mobExperiencePoints(const entity::EntityTypeDefinition& type) {
    if (type.category != entity::EntityTypeDefinition::Category::Monster)
        return 0.0f;
    // Java EnderDragonEntity drops XP orbs worth 12000 (first kill) or
    // 500 — awarded separately in the dead-entity sweep, not here.
    if (type.identifier == "minecraft:ender_dragon") return 0.0f;
    if (type.identifier == "minecraft:blaze") return 10.0f;
    return 5.0f;
}
} // namespace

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

void IntegratedServer::setItemCooldown(
    int itemId, std::chrono::steady_clock::time_point end) {
    {
        std::lock_guard<std::mutex> lock(cooldownMutex_);
        itemCooldowns_[itemId] = end;
    }
    if (!networkHandler_) return;
    // Java ServerItemCooldownManager.onCooldownUpdate: packet carries the
    // duration in ticks (client derives progress from wall-clock time).
    const auto remainingMs = std::chrono::duration_cast<std::chrono::milliseconds>(
        end - std::chrono::steady_clock::now()).count();
    auto packet = std::make_shared<
        ::network::packet::s2c::play::CooldownUpdateS2CPacket>();
    packet->itemId = itemId;
    packet->cooldown = static_cast<int>((remainingMs + 25) / 50);
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}

bool IntegratedServer::isItemOnCooldown(int itemId) const {
    std::lock_guard<std::mutex> lock(cooldownMutex_);
    const auto it = itemCooldowns_.find(itemId);
    return it != itemCooldowns_.end() &&
           std::chrono::steady_clock::now() < it->second;
}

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
            packet->teleportId = armTeleportConfirm();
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
            packet->teleportId = armTeleportConfirm();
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

int IntegratedServer::safeSpawnColumnY(world::ServerWorld* world,
                                       int x, int z, bool requireGround) {
    if (!world) return -1;
    const int topY = 255;
    const auto defAt = [&](int y) -> const block::BlockDefinition& {
        return block::Blocks::fromRawId(world->getBlock(x, y, z));
    };
    // Highest solid, non-fluid block — Java's MOTION_BLOCKING heightmap.
    int topSolid = -1;
    for (int y = topY; y >= 0; --y) {
        const auto& def = defAt(y);
        if (def.solid && !def.fluid) { topSolid = y; break; }
    }
    if (topSolid < 0) return -1;
    // Fluid sitting on top of the ground (ocean/river/pool) — Java rejects
    // these columns via the WORLD_SURFACE vs OCEAN_FLOOR heightmap check.
    for (int y = topSolid + 1; y <= topY; ++y) {
        if (defAt(y).fluid) return -1;
    }
    const auto groundLike = [](const block::BlockDefinition& def) {
        if (def.naturalDirt || def.naturalStone) return true;
        return def.name.find("sand") != std::string::npos ||
               def.name.find("gravel") != std::string::npos ||
               def.name.find("snow") != std::string::npos;
    };
    const auto passable = [&](int y) {
        const auto& def = defAt(y);
        return !def.solid && !def.fluid;
    };
    // Walk down past buried/non-natural blocks to the standable surface,
    // like OverworldDimension.getTopSpawningBlockPosition scanning down
    // from the heightmap for the biome's top material. Bounded near the
    // top so the scan can't descend into caves.
    const int floor = std::max(1, topSolid - 8);
    for (int y = topSolid; y >= floor; --y) {
        const auto& def = defAt(y);
        if (!def.solid || def.fluid) continue;
        if (requireGround && !groundLike(def)) continue;
        if (!passable(y + 1) || !passable(y + 2)) continue;
        return y + 1;
    }
    return -1;
}

void IntegratedServer::findSafeSpawnPosition(world::ServerWorld* world,
                                             double& x, double& y, double& z) {
    if (!world) return;
    const int sx = static_cast<int>(std::floor(x));
    const int sz = static_cast<int>(std::floor(z));
    int bestX = sx, bestZ = sz, feetY = -1;
    // Java's searches (ServerWorld.init chunk spiral, bed wake-up positions)
    // expand outward from the spawn point — same here, first on natural
    // ground then on any solid surface (player-built platforms count).
    for (int pass = 0; pass < 2 && feetY < 0; ++pass) {
        const bool requireGround = pass == 0;
        const int maxRadius = requireGround ? 16 : 8;
        feetY = safeSpawnColumnY(world, sx, sz, requireGround);
        if (feetY >= 0) break;
        for (int radius = 1; radius <= maxRadius && feetY < 0; ++radius) {
            for (int dx = -radius; dx <= radius && feetY < 0; ++dx) {
                for (int dz = -radius; dz <= radius; ++dz) {
                    if (std::max(std::abs(dx), std::abs(dz)) != radius) continue;
                    const int candidate =
                        safeSpawnColumnY(world, sx + dx, sz + dz, requireGround);
                    if (candidate < 0) continue;
                    feetY = candidate;
                    bestX = sx + dx;
                    bestZ = sz + dz;
                    break;
                }
            }
        }
    }
    x = bestX + 0.5;
    z = bestZ + 0.5;
    if (feetY >= 0) y = static_cast<double>(feetY);
    // Java PlayerManager.respawnPlayer: while the player box still
    // collides and y < 255, lift one block and retry.
    for (int i = 0; i < 255 && y < 255.0; ++i) {
        if (!world->collides(Math::Box(x - 0.3, y, z - 0.3,
                                       x + 0.3, y + 1.8, z + 0.3)))
            break;
        y += 1.0;
    }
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
}

void IntegratedServer::configureAutosave(std::shared_ptr<::world::WorldSaveHandler> saveHandler,
                                          std::string playerUuid, std::string gameMode,
                                          std::string levelName, int spawnX, int spawnY, int spawnZ,
                                          int difficulty) {
    difficulty_.store(std::clamp(difficulty, 0, 3));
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
    networkHandler_->setCraftResultCallback([this](const inventory::ItemStack& carried) {
        handleCraftResult(carried);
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
    networkHandler_->setEntityInteractCallback([this](int entityId) {
        handleEntityInteract(entityId);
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
    networkHandler_->setTeleportConfirmCallback([this](std::int32_t teleportId) {
        // Java handleAcceptTeleportPacket: only the awaited id clears the gate.
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        if (awaitingTeleportId_ == teleportId) awaitingTeleportId_ = -1;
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
    if (packet.action == Action::DROP_ITEM ||
        packet.action == Action::DROP_ALL_ITEMS) {
        // Java ServerPlayNetworkHandler: DROP_ITEM -> dropSelectedItem(false),
        // DROP_ALL_ITEMS -> dropSelectedItem(true); spectators were already
        // filtered out by the network handler.
        dropSelectedItem(packet.action == Action::DROP_ALL_ITEMS);
        return;
    }
    if (packet.action == Action::SWAP_HELD_ITEMS) {
        // Java ServerPlayerEntity.swapHandStacks: exchange the selected
        // hotbar stack with the off-hand stack.
        {
            std::lock_guard<std::mutex> lock(inventoryMutex_);
            const int slot = playerInventory_.getSelectedSlot();
            if (slot >= 0 && slot < inventory::PlayerInventory::HOTBAR_SIZE) {
                std::swap(playerInventory_.main[slot], playerInventory_.offHand[0]);
            }
        }
        // Hand swap re-equips the main hand — restart the attack-charge
        // meter like a hotbar slot change.
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            lastAttackTime_ = std::chrono::steady_clock::now();
            hasAttacked_ = true;
        }
        sendInventorySync();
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
        inventory::ItemStack held;
        {
            std::lock_guard<std::mutex> lock(inventoryMutex_);
            held = playerInventory_.main[playerInventory_.getSelectedSlot()];
        }
        dropBlockLoot(targetId, packet.blockX + 0.5, packet.blockY + 0.5,
                      packet.blockZ + 0.5, &held);
    }
    if (serverWorld_->setBlock(packet.blockX, packet.blockY, packet.blockZ, 0)) {
        sendBlockUpdate(packet.blockX, packet.blockY, packet.blockZ, 0, playerDimension_);
        // Java DoorBlock.onBreak/onStateReplaced: breaking either half
        // removes the whole door (one item drop, handled above).
        const auto& targetDef = block::Blocks::fromRawId(targetId);
        const std::string& targetName = targetDef.name;
        if (targetName.size() >= 5 &&
            targetName.compare(targetName.size() - 5, 5, "_door") == 0) {
            const std::string key = block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(targetId));
            const int otherY = packet.blockY +
                (key.find("half=upper") != std::string::npos ? -1 : 1);
            const std::uint16_t otherId =
                serverWorld_->getBlock(packet.blockX, otherY, packet.blockZ);
            if (block::Blocks::fromRawId(otherId).name == targetName &&
                serverWorld_->setBlock(packet.blockX, otherY, packet.blockZ, 0)) {
                sendBlockUpdate(packet.blockX, otherY, packet.blockZ, 0,
                                playerDimension_);
            }
        } else if (targetName.size() >= 4 &&
                   targetName.compare(targetName.size() - 4, 4, "_bed") == 0) {
            // Java BedBlock.onBreak/onStateReplaced: breaking either half
            // removes the whole bed. The head state's loot table is the only
            // one that drops an item, so the other half is removed silently.
            const std::string key = block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(targetId));
            std::string facing = "south";
            std::string part = "foot";
            std::size_t start = 0;
            while (start <= key.size()) {
                const std::size_t sep = key.find(';', start);
                const std::string kv = key.substr(
                    start, sep == std::string::npos
                               ? std::string::npos
                               : sep - start);
                const std::size_t eq = kv.find('=');
                if (eq != std::string::npos) {
                    const std::string prop = kv.substr(0, eq);
                    const std::string value = kv.substr(eq + 1);
                    if (prop == "facing") facing = value;
                    else if (prop == "part") part = value;
                }
                if (sep == std::string::npos) break;
                start = sep + 1;
            }
            int dx = 0, dz = 0;
            if (facing == "north") dz = -1;
            else if (facing == "south") dz = 1;
            else if (facing == "west") dx = -1;
            else dx = 1;
            if (part == "head") { dx = -dx; dz = -dz; }
            const int otherX = packet.blockX + dx;
            const int otherZ = packet.blockZ + dz;
            const std::uint16_t otherId =
                serverWorld_->getBlock(otherX, packet.blockY, otherZ);
            if (block::Blocks::fromRawId(otherId).name == targetName &&
                serverWorld_->setBlock(otherX, packet.blockY, otherZ, 0)) {
                sendBlockUpdate(otherX, packet.blockY, otherZ, 0,
                                playerDimension_);
            }
        }
    }
}

void IntegratedServer::handleBlockInteract(
    const ::network::packet::c2s::play::PlayerInteractBlockC2CPacket& packet,
    int selectedSlot) {
    if (!serverWorld_ || selectedSlot < 0 || selectedSlot >= inventory::PlayerInventory::HOTBAR_SIZE)
        return;

    // Java DoorBlock/TrapdoorBlock/FenceGateBlock.onUse: clicking toggles
    // "open". Doors flip both halves; trapdoors/gates are single blocks.
    // Chests open their container GUI. All run before item use so they
    // work with an empty hand.
    {
        const std::uint16_t doorId =
            serverWorld_->getBlock(packet.blockX, packet.blockY, packet.blockZ);
        const auto& doorDef = block::Blocks::fromRawId(doorId);
        const std::string& doorName = doorDef.name;
        const auto endsWith = [&](const char* suffix) {
            const std::size_t n = std::strlen(suffix);
            return doorName.size() >= n &&
                   doorName.compare(doorName.size() - n, n, suffix) == 0;
        };
        const bool isDoor = endsWith("_door");
        const bool isTrapdoor = endsWith("_trapdoor");
        const bool isGate = endsWith("_fence_gate");
        if (isDoor || isTrapdoor || isGate) {
            auto flipOpen = [&](int x, int y, int z, std::uint16_t id) {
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
                    block::Blocks::stateId(doorName, props));
                serverWorld_->setBlock(x, y, z, next);
                sendBlockUpdate(x, y, z, next, playerDimension_);
            };
            flipOpen(packet.blockX, packet.blockY, packet.blockZ, doorId);
            if (isDoor) {
                // Doors are two blocks tall — flip the other half too.
                const std::string key = block::Blocks::stateKeyOf(
                    static_cast<block::BlockId>(doorId));
                const int otherY =
                    packet.blockY + (key.find("half=upper") != std::string::npos ? -1 : 1);
                const std::uint16_t otherId =
                    serverWorld_->getBlock(packet.blockX, otherY, packet.blockZ);
                if (block::Blocks::fromRawId(otherId).name == doorName)
                    flipOpen(packet.blockX, otherY, packet.blockZ, otherId);
            }
            return;
        }
        if (doorName == "minecraft:chest" ||
            doorName == "minecraft:trapped_chest") {
            openChest(playerDimension_, packet.blockX, packet.blockY,
                      packet.blockZ);
            return;
        }
        // Java CraftingTableBlock.activate: opens the 3x3 crafting
        // container, even with an empty hand.
        if (doorName == "minecraft:crafting_table") {
            openCrafting(packet.blockX, packet.blockY, packet.blockZ);
            return;
        }
        // Java AbstractFurnaceBlock.activate: opens the furnace-family
        // container (input/fuel/output + burn/cook progress).
        if (doorName == "minecraft:furnace" ||
            doorName == "minecraft:blast_furnace" ||
            doorName == "minecraft:smoker") {
            const int furnaceType = doorName == "minecraft:blast_furnace" ? 1
                : doorName == "minecraft:smoker" ? 2 : 0;
            openFurnace(playerDimension_, packet.blockX, packet.blockY,
                        packet.blockZ, furnaceType);
            return;
        }
        // Java AnvilBlock.activate: opens the anvil container (two
        // inputs + computed repair/rename result).
        if (doorName == "minecraft:anvil" ||
            doorName == "minecraft:chipped_anvil" ||
            doorName == "minecraft:damaged_anvil") {
            openAnvil(playerDimension_, packet.blockX, packet.blockY,
                      packet.blockZ);
            return;
        }
        // Java EnchantingTableBlock.activate: opens the enchanting
        // container even with an empty hand.
        if (doorName == "minecraft:enchanting_table") {
            openEnchanting(playerDimension_, packet.blockX, packet.blockY,
                           packet.blockZ);
            return;
        }
        // Java BedBlock.activate: beds can't be used outside the
        // Overworld (canPlayersSleep() is false in the Nether and the
        // End) — using one removes it and triggers a power-5 explosion.
        // In the Overworld the bed sleeps the player instead.
        if (endsWith("_bed")) {
            if (playerDimension_ == ::world::Dimension::Overworld) {
                trySleepBed(packet.blockX, packet.blockY, packet.blockZ);
                return;
            }
            const std::string bedKey = block::Blocks::stateKeyOf(
                static_cast<block::BlockId>(doorId));
            std::string facing = "south";
            std::string part = "foot";
            std::size_t keyStart = 0;
            while (keyStart <= bedKey.size()) {
                const std::size_t sep = bedKey.find(';', keyStart);
                const std::string kv = bedKey.substr(
                    keyStart, sep == std::string::npos
                                  ? std::string::npos
                                  : sep - keyStart);
                const std::size_t eq = kv.find('=');
                if (eq != std::string::npos) {
                    const std::string prop = kv.substr(0, eq);
                    const std::string value = kv.substr(eq + 1);
                    if (prop == "facing") facing = value;
                    else if (prop == "part") part = value;
                }
                if (sep == std::string::npos) break;
                keyStart = sep + 1;
            }
            int otherDX = 0, otherDZ = 0;
            if (facing == "north") otherDZ = -1;
            else if (facing == "south") otherDZ = 1;
            else if (facing == "west") otherDX = -1;
            else otherDX = 1;
            if (part == "head") { otherDX = -otherDX; otherDZ = -otherDZ; }
            const int otherX = packet.blockX + otherDX;
            const int otherZ = packet.blockZ + otherDZ;
            const std::uint16_t otherBedId =
                serverWorld_->getBlock(otherX, packet.blockY, otherZ);

            serverWorld_->setBlock(packet.blockX, packet.blockY,
                                   packet.blockZ, 0);
            sendBlockUpdate(packet.blockX, packet.blockY, packet.blockZ, 0,
                            playerDimension_);
            if (block::Blocks::fromRawId(otherBedId).name == doorName &&
                serverWorld_->setBlock(otherX, packet.blockY, otherZ, 0)) {
                sendBlockUpdate(otherX, packet.blockY, otherZ, 0,
                                playerDimension_);
            }
            explodeAt(packet.blockX + 0.5, packet.blockY + 0.5,
                      packet.blockZ + 0.5, 5.0f);
            return;
        }
    }

    // Java: ServerPlayerInteractionManager.interactBlock — only the held
    // item's useOnBlock runs here. use() arrives through the separate
    // PlayerInteractItem packet, like the real server; falling through to
    // use() here would double-process items (a placed bucket would
    // immediately pick the fluid back up).
    const bool offHand = packet.hand == 1;
    inventory::ItemStack stack;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        if (offHand) {
            stack = playerInventory_.getSlotByIndex(
                inventory::PlayerInventory::OFFHAND_INDEX);
        } else {
            playerInventory_.setSelectedSlot(selectedSlot);
            stack = playerInventory_.getMainHandStack();
        }
    }
    if (stack.isEmpty()) return;

    item::Item* itemObj = inventory::ItemRegistry::itemForId(stack.item);
    if (!itemObj) return;
    // Java ServerPlayerInteractionManager.interactBlock: cooled-down items
    // skip useOnBlock too.
    if (isItemOnCooldown(stack.item)) return;

    item::ItemUsageContext context;
    context.world = serverWorld_;
    context.stack = &stack;
    context.inventory = &playerInventory_;
    context.slot = offHand ? inventory::PlayerInventory::OFFHAND_INDEX
                           : selectedSlot;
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
        if (offHand) {
            playerInventory_.setSlotByIndex(
                inventory::PlayerInventory::OFFHAND_INDEX, stack);
        } else {
            playerInventory_.setStack(selectedSlot, stack);
        }
    }
    if (stackChanged) sendInventorySync();
    if (result == item::ActionResult::SUCCESS) {
        // Items with a use timer (food/drink) start "using"; the finish
        // fires from tickUsingItem after maxUseTime ticks.
        if (itemObj->getMaxUseTime() > 0) {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            usingItemId_ = stack.item;
            usingItemSlot_ = offHand ? inventory::PlayerInventory::OFFHAND_INDEX
                                     : selectedSlot;
            usingItemTicksLeft_ = itemObj->getMaxUseTime();
        }
        sendVitalsUpdate();
        sendEffectsUpdate();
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
    // Java ServerPlayerInteractionManager.interactItem: items on cooldown
    // ignore the interaction entirely.
    if (isItemOnCooldown(stack.item)) return;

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
    // Java ServerPlayerEntity.openEditBookScreen: WrittenBookItem.use
    // asks the client to open the BookScreen for this hand.
    context.openWrittenBook = [this, hand]() {
        if (!networkHandler_) return;
        auto packet = std::make_shared<
            ::network::packet::s2c::play::OpenWrittenBookS2CPacket>();
        packet->hand = hand;
        networkHandler_->sendPacket(packet);
    };

    item::ActionResult result;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        result = itemObj->use(context);
        playerInventory_.setSlotByIndex(slotIndex, stack);
        if (result == item::ActionResult::SUCCESS) {
            ::util::Logger::info("Armor", "use() slot=" +
                std::to_string(slotIndex) + " wrote item=" +
                std::to_string(stack.item) + " count=" +
                std::to_string(stack.count) + " hand=" +
                std::to_string(hand));
        }
    }
    if (stackChanged) sendInventorySync();
    if (result == item::ActionResult::SUCCESS) {
        // Java ChorusFruitItem/EnderPearlItem: successful use starts the
        // item cooldown (sends CooldownUpdateS2CPacket to the client).
        const int cdTicks = itemObj->getUseCooldownTicks();
        if (cdTicks > 0) {
            setItemCooldown(stack.item,
                std::chrono::steady_clock::now() +
                    std::chrono::milliseconds(cdTicks * 50));
        }
        if (itemObj->getMaxUseTime() > 0) {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            usingItemId_ = stack.item;
            usingItemSlot_ = slotIndex;
            usingItemTicksLeft_ = itemObj->getMaxUseTime();
        }
        sendVitalsUpdate();
        sendEffectsUpdate();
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
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        usingItemId_ = 0;
        usingItemSlot_ = -1;
        usingItemTicksLeft_ = 0;
    }
    sendEffectsUpdate();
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
    double respawnX = saveSpawnX_ + 0.5;
    double respawnY = saveSpawnY_;
    double respawnZ = saveSpawnZ_ + 0.5;
    const bool dimensionSwitch = playerDimension_ != ::world::Dimension::Overworld;
    // Java PlayerManager.respawnPlayer: the spawn point is resolved to a
    // safe standable position (bed wake-up spot or nearby dry land) and
    // the player box is lifted out of any residual collision — the stored
    // Y is only a hint since terrain may have changed since it was set.
    findSafeSpawnPosition(worldFor(::world::Dimension::Overworld),
                          respawnX, respawnY, respawnZ);
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerVitals_.maxHealth = 20.0f; // base before HEALTH_BOOST is cleared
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
        // Java: the respawned ServerPlayerEntity starts with no status
        // effects — clear the list plus the absorption/health-boost
        // bonuses they granted.
        playerEffects_.clear();
        absorptionAmount_ = 0.0f;
        absorptionBonus_ = 0.0f;
        maxHealthBonus_ = 0.0f;
        effectsDirty_ = true;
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
    packet->teleportId = armTeleportConfirm();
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

void IntegratedServer::tickWorldTime() {
    if (!networkHandler_) return;
    // Java ServerLevelData: world age and time-of-day advance once per
    // tick; the Overworld is the only dimension with a day/night cycle.
    ++worldAgeTicks_;
    overworldTimeOfDay_ = (overworldTimeOfDay_ + 1) % 24000;
    auto packet =
        std::make_shared<::network::packet::s2c::play::WorldTimeUpdateS2CPacket>();
    packet->time = worldAgeTicks_;
    packet->timeOfDay = overworldTimeOfDay_;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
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
    // Java wakeUp: the clock jumps to the next 06:00 (timeOfDay 0).
    overworldTimeOfDay_ = 0;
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
            // Java ItemStack.damage -> break: stack empties, damage resets.
            if (stack.damage >= maxD) stack = inventory::ItemStack{};
        }
    }
    if (changed) sendInventorySync();
}

// Java LivingEntity.applyDamage ordering for the player: armor ->
// enchantments (RESISTANCE lives in applyEnchantmentsToDamage) ->
// absorption -> health. Call with playerStateMutex_ held.
float IntegratedServer::damagePlayerLocked(float amount, bool useArmor,
                                           bool useResistance,
                                           PlayerDamageKind kind) {
    // Java: creative/spectator players are invulnerable.
    if (saveGameMode_ == "creative" || saveGameMode_ == "spectator")
        return 0.0f;
    if (amount <= 0.0f || playerVitals_.health <= 0.0f) return 0.0f;
    // Java applyArmorToDamage: damageArmor(rawAmount) runs before the
    // armor reduction, and only when the source doesn't bypass armor
    // (falls do — DamageSources.FELL bypassesArmor).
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
    playerVitals_.health = std::max(
        0.0f, playerVitals_.health - healthDamage);
    return healthDamage;
}

void IntegratedServer::tickStatusEffects() {
    bool changed = false;
    bool absorptionChanged = false;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        // Java: dead entities don't tick status effects.
        if (playerVitals_.health <= 0.0f) return;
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
            // Java: addExhaustion(0.005 * (amp+1)) every tick.
            exhaustionLevel_ = std::min(
                40.0f, exhaustionLevel_ +
                           0.005f * static_cast<float>(e->amplifier + 1));
        }
        absorptionChanged = absorptionAmount_ != prevAbsorption;
    }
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
    ::util::Logger::info("Fx", "sendEffectsUpdate: " +
        std::to_string(packet->effects.size()) + " effects");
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
                playerVitals_.foodLevel = std::min(
                    20, playerVitals_.foodLevel + amplifier + 1);
                playerVitals_.saturation = std::min(
                    static_cast<float>(playerVitals_.foodLevel),
                    playerVitals_.saturation + 1.0f);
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
        }
    }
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
    sendEffectsUpdate();
    return true;
}

void IntegratedServer::tickPlayerVitals() {
    // Java: creative/spectator players are invulnerable (abilities.invulnerable).
    if (saveGameMode_ == "creative" || saveGameMode_ == "spectator") return;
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
    bool inFire = false, inLava = false, feetInWater = false;
    {
        const auto& feetDef = block::Blocks::fromRawId(serverWorld_->getBlock(
            static_cast<int>(std::floor(px)),
            static_cast<int>(std::floor(py)),
            static_cast<int>(std::floor(pz))));
        inFire = feetDef.name == "minecraft:fire" ||
                 feetDef.name == "minecraft:magma_block" ||
                 feetDef.name == "minecraft:campfire" ||
                 feetDef.name == "minecraft:soul_campfire";
        inLava = feetDef.fluid && feetDef.name.find("lava") != std::string::npos;
        feetInWater = feetDef.fluid &&
                      feetDef.name.find("water") != std::string::npos;
    }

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
            damagePlayerLocked(4.0f, false, false);
        }
        // Java: fire/lava damage sources are fire — FIRE_RESISTANCE
        // negates them entirely.
        if ((inFire || inLava) && !fireResist) {
            if (++hazardTicks_ % 10 == 0) {
                damagePlayerLocked(inLava ? 4.0f : 1.0f, true, true,
                                   PlayerDamageKind::kFire);
            }
        } else {
            hazardTicks_ = 0;
        }

        // Java Entity.baseTick fire model: fire sources ignite the entity
        // (fireTicks counts to 0 then setOnFireFor — 8s for fire blocks,
        // 15s refreshed every tick in lava), fireTicks>0 deals 1.0 ON_FIRE
        // every 20 ticks, water extinguishes, fire resistance makes the
        // entity fire-immune (burns out 4x faster). FIRE_PROTECTION
        // shortens the ignition duration via transformFireDuration.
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
        const int prevFireTicks = playerFireTicks_;
        if (inLava && !fireResist) {
            playerFireTicks_ =
                std::max(playerFireTicks_, igniteTicks(15));
        } else if (inFire && !fireResist && playerFireTicks_ <= 0) {
            playerFireTicks_ = igniteTicks(8);
        }
        // Water extinguishes (Java isWet -> extinguish).
        if (playerFireTicks_ > 0 && (submerged || feetInWater)) {
            playerFireTicks_ = 0;
        }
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
        // Resync only on the burning boundary — the client counts the
        // remaining ticks down locally between packets.
        if ((playerFireTicks_ > 0) != (prevFireTicks > 0)) effectsDirty_ = true;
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
        // Java PlayerEntity.method_7282: on-ground sprinting adds
        // 0.1 * distanceBlocks exhaustion per tick; swimming adds
        // 0.01 * distance; walking/sneaking add nothing. Sprint state
        // comes from the client's ClientCommandC2SPacket.
        if (hungerPosInit_) {
            const double mdx = playerX_ - hungerLastX_;
            const double mdz = playerZ_ - hungerLastZ_;
            const double moveDist = std::sqrt(mdx * mdx + mdz * mdz);
            if (moveDist > 1e-4) {
                const bool sprinting = networkHandler_ &&
                                       networkHandler_->isSprinting();
                if (submerged) {
                    exhaustionLevel_ = std::min(
                        exhaustionLevel_ + 0.01f * static_cast<float>(moveDist), 40.0f);
                } else if (sprinting && playerOnGround_) {
                    exhaustionLevel_ = std::min(
                        exhaustionLevel_ + 0.1f * static_cast<float>(moveDist), 40.0f);
                }
            }
        }
        hungerLastX_ = playerX_;
        hungerLastZ_ = playerZ_;
        hungerPosInit_ = true;

        // Java HungerManager.update: exhaustion > 4 drains saturation
        // first, then food (never on peaceful).
        if (exhaustionLevel_ > 4.0f) {
            exhaustionLevel_ -= 4.0f;
            if (playerVitals_.saturation > 0.0f) {
                playerVitals_.saturation =
                    std::max(playerVitals_.saturation - 1.0f, 0.0f);
            } else if (difficulty_.load() != 0) {
                playerVitals_.foodLevel =
                    std::max(playerVitals_.foodLevel - 1, 0);
            }
        }

        // Java: canFoodHeal = alive and below max health; natural
        // regeneration gamerule assumed on.
        const bool canFoodHeal = playerVitals_.health > 0.0f &&
                                 playerVitals_.health < playerVitals_.maxHealth;
        if (playerVitals_.saturation > 0.0f && canFoodHeal &&
            playerVitals_.foodLevel >= 20) {
            if (++foodStarvationTimer_ >= 10) {
                const float f = std::min(playerVitals_.saturation, 6.0f);
                playerVitals_.health = std::min(
                    playerVitals_.maxHealth, playerVitals_.health + f / 6.0f);
                exhaustionLevel_ = std::min(exhaustionLevel_ + f, 40.0f);
                foodStarvationTimer_ = 0;
            }
        } else if (playerVitals_.foodLevel >= 18 && canFoodHeal) {
            if (++foodStarvationTimer_ >= 80) {
                playerVitals_.health =
                    std::min(playerVitals_.maxHealth, playerVitals_.health + 1.0f);
                exhaustionLevel_ = std::min(exhaustionLevel_ + 6.0f, 40.0f);
                foodStarvationTimer_ = 0;
            }
        } else if (playerVitals_.foodLevel <= 0) {
            // Java starvation: STARVE bypasses armor; easy can't drop
            // below 10 HP, normal below 1 HP, hard has no floor.
            if (++foodStarvationTimer_ >= 80) {
                const int diff = difficulty_.load();
                if (playerVitals_.health > 10.0f || diff == 3 ||
                    (playerVitals_.health > 1.0f && diff == 2)) {
                    playerVitals_.health = std::max(
                        0.0f, playerVitals_.health - 1.0f);
                }
                foodStarvationTimer_ = 0;
            }
        } else {
            foodStarvationTimer_ = 0;
        }

        // Java PlayerEntity.tickMovement peaceful branch: free heal and
        // food top-up every 20/10 ticks.
        if (difficulty_.load() == 0) {
            if (++peacefulTickCounter_ % 20 == 0 &&
                playerVitals_.health < playerVitals_.maxHealth) {
                playerVitals_.health = std::min(
                    playerVitals_.maxHealth, playerVitals_.health + 1.0f);
            }
            if (peacefulTickCounter_ % 10 == 0 &&
                playerVitals_.foodLevel < 20) {
                ++playerVitals_.foodLevel;
            }
        } else {
            peacefulTickCounter_ = 0;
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
        if (ddx * ddx + ddy * ddy + ddz * ddz >= 36.0) {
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
        if (xp > 0.0f) addExperience(xp);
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
        // Java: killing a mob drops XP orbs worth experiencePoints —
        // awarded directly (no orb entity in this codebase).
        if (deadMobExperience > 0.0f) addExperience(deadMobExperience);
    }
    return true;
}

// ---- Villager trading (Java VillagerEntity + MerchantContainer) ----
// Caller must hold animalsMutex_ for villagerTradeState/sendMerchantOffers.

void IntegratedServer::assignVillagerTradeState(int entityId) {
    std::lock_guard<std::mutex> lock(animalsMutex_);
    if (villagerTrades_.count(entityId)) return;
    village::VillagerTradeState state;
    state.type = villagerTypeFor(entityId);
    state.profession = rollVillagerProfession(entityId);
    state.offerUses.assign(
        village::offerUsesSize(state.profession, state.level), 0);
    villagerTrades_.emplace(entityId, std::move(state));
}

village::VillagerTradeState& IntegratedServer::villagerTradeState(
    int entityId, double, double, double) {
    // Caller must hold animalsMutex_.
    auto it = villagerTrades_.find(entityId);
    if (it != villagerTrades_.end()) return it->second;
    // Lazily create (e.g. villagers spawned before this feature or loaded
    // from an old save): assign a fresh profession like assignVillagerTradeState.
    village::VillagerTradeState state;
    state.type = villagerTypeFor(entityId);
    state.profession = rollVillagerProfession(entityId);
    state.offerUses.assign(
        village::offerUsesSize(state.profession, state.level), 0);
    return villagerTrades_.emplace(entityId, std::move(state)).first->second;
}

void IntegratedServer::sendVillagerVariant(int entityId) {
    // Caller must hold animalsMutex_. Java composites villager.png +
    // type/{type}.png + profession/{profession}.png +
    // profession_level/{level}.png — the variant string carries
    // "type/profession/level" (profession may be empty for the
    // unemployed, who still wear their type outfit).
    std::string skin;
    auto it = villagerTrades_.find(entityId);
    if (it != villagerTrades_.end()) {
        const auto& state = it->second;
        skin = std::string(village::typeSkinName(state.type)) + "/" +
               village::professionSkinName(state.profession) + "/" +
               std::to_string(state.level);
    }
    auto packet = std::make_shared<
        ::network::packet::s2c::play::EntityVariantS2CPacket>();
    packet->entityId = entityId;
    packet->variant = skin;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (networkHandler_) networkHandler_->sendPacket(packet);
}

std::string IntegratedServer::villagerTitle(int entityId) {
    const auto it = villagerTrades_.find(entityId);
    if (it == villagerTrades_.end()) return "Villager";
    const auto prof = it->second.profession;
    if (prof == village::VillagerProfession::Nitwit) return "Nitwit";
    if (prof == village::VillagerProfession::None) return "Villager";
    return village::professionDisplayName(prof);
}

// ---- Villager POI job sites (Java PoiManager + VillagerEntity brain) ----
// All three run on the animal thread with animalsMutex_ already held.

village::VillagerType IntegratedServer::villagerTypeFor(int entityId) {
    // Caller must hold animalsMutex_.
    if (!biomeLookup_) return village::VillagerType::Plains;
    const auto it = animals_.find(entityId);
    if (it == animals_.end() || !it->second) return village::VillagerType::Plains;
    const auto& biome = biomeLookup_(
        static_cast<int>(std::floor(it->second->getX())),
        static_cast<int>(std::floor(it->second->getZ())));
    return village::villagerTypeForBiome(biome.name);
}

bool IntegratedServer::villagerNeedsJob(int entityId) {
    auto& state = villagerTradeState(entityId, 0, 0, 0);
    return state.profession == village::VillagerProfession::None;
}

std::optional<Math::Vec3d> IntegratedServer::findJobSite(
    double x, double y, double z, double maxDist) {
    if (!serverWorld_) return std::nullopt;
    const int cx = static_cast<int>(std::floor(x));
    const int cy = static_cast<int>(std::floor(y));
    const int cz = static_cast<int>(std::floor(z));
    const int r = static_cast<int>(std::ceil(maxDist));
    const double maxDistSq = maxDist * maxDist;
    double bestSq = maxDistSq;
    std::optional<Math::Vec3d> best;
    std::uint16_t blockId = 0;
    // Job sites sit on the surface/inside buildings: ±10 vertically is
    // generous (Java POIs are section-indexed, effectively unlimited).
    // Columns (bx,bz) are outermost so one chunk probe skips 21 lookups.
    for (int bx = cx - r; bx <= cx + r; ++bx) {
        for (int bz = cz - r; bz <= cz + r; ++bz) {
            if (!serverWorld_->getBlockIfLoaded(
                    bx, std::clamp(cy, 0, 255), bz, blockId))
                continue;
            for (int by = std::max(0, cy - 10);
                 by <= std::min(255, cy + 10); ++by) {
                const double dx = bx + 0.5 - x;
                const double dy = by + 0.5 - y;
                const double dz = bz + 0.5 - z;
                const double distSq = dx * dx + dy * dy + dz * dz;
                if (distSq >= bestSq) continue;
                if (claimedJobSites_.count({bx, by, bz})) continue;
                if (!serverWorld_->getBlockIfLoaded(bx, by, bz, blockId))
                    continue;
                if (!village::isJobSiteBlock(
                        block::Blocks::fromRawId(blockId).name)) continue;
                bestSq = distSq;
                best = Math::Vec3d(bx + 0.5, by + 0.5, bz + 0.5);
            }
        }
    }
    return best;
}

bool IntegratedServer::claimJobSite(int entityId, const Math::Vec3d& pos) {
    const int bx = static_cast<int>(std::floor(pos.x));
    const int by = static_cast<int>(std::floor(pos.y));
    const int bz = static_cast<int>(std::floor(pos.z));
    if (claimedJobSites_.count({bx, by, bz})) return false;
    std::uint16_t blockId = 0;
    if (!serverWorld_ ||
        !serverWorld_->getBlockIfLoaded(bx, by, bz, blockId)) return false;
    const auto profession = village::professionForJobBlock(
        block::Blocks::fromRawId(blockId).name);
    if (profession == village::VillagerProfession::None) return false;
    claimedJobSites_[{bx, by, bz}] = entityId;
    auto& state = villagerTradeState(entityId, 0, 0, 0);
    if (state.profession == village::VillagerProfession::Nitwit) {
        // Java: nitwits never take jobs — shouldn't happen (the goal only
        // runs for unemployed villagers) but guard anyway.
        claimedJobSites_.erase({bx, by, bz});
        return false;
    }
    state.profession = profession;
    // Java fillRecipes: profession change re-rolls the offer list; per-offer
    // uses reset since spec ordinals differ between professions.
    state.offerUses.assign(
        village::offerUsesSize(profession, state.level), 0);
    // Profession change -> new villager skin (Java tracked data).
    sendVillagerVariant(entityId);
    return true;
}

bool IntegratedServer::setDoorOpenState(int x, int y, int z, bool open) {
    if (!serverWorld_) return false;
    const std::uint16_t id = serverWorld_->getBlock(x, y, z);
    const auto& def = block::Blocks::fromRawId(id);
    const std::string& name = def.name;
    // Java DoorInteractGoal.isWoodenDoor: DoorBlock with Material.WOOD —
    // every *_door except iron_door in 1.14.4.
    if (name.size() < 5 ||
        name.compare(name.size() - 5, 5, "_door") != 0 ||
        name == "minecraft:iron_door") return false;

    const auto setHalf = [&](int hx, int hy, int hz) {
        const std::uint16_t hid = serverWorld_->getBlock(hx, hy, hz);
        if (block::Blocks::fromRawId(hid).name != name) return;
        const std::string key = block::Blocks::stateKeyOf(
            static_cast<block::BlockId>(hid));
        if (key.empty()) return;
        std::unordered_map<std::string, std::string> props;
        std::size_t start = 0;
        while (start <= key.size()) {
            const std::size_t sep = key.find(';', start);
            const std::string kv = key.substr(
                start, sep == std::string::npos ? std::string::npos : sep - start);
            const std::size_t eq = kv.find('=');
            if (eq != std::string::npos)
                props[kv.substr(0, eq)] = kv.substr(eq + 1);
            if (sep == std::string::npos) break;
            start = sep + 1;
        }
        props["open"] = open ? "true" : "false";
        const std::uint16_t next = static_cast<std::uint16_t>(
            block::Blocks::stateId(name, props));
        if (serverWorld_->setBlock(hx, hy, hz, next)) {
            sendBlockUpdate(hx, hy, hz, next, playerDimension_);
        }
    };
    setHalf(x, y, z);
    // Doors are two blocks tall — apply to the other half as well.
    const std::string key = block::Blocks::stateKeyOf(static_cast<block::BlockId>(id));
    setHalf(x, y + (key.find("half=upper") != std::string::npos ? -1 : 1), z);
    return true;
}

void IntegratedServer::sendMerchantOffers(
    int entityId, const village::VillagerTradeState& state) {
    auto packet = std::make_shared<::network::packet::s2c::play::OpenMerchantS2CPacket>();
    packet->entityId = entityId;
    packet->title = villagerTitle(entityId);
    packet->level = state.level;
    packet->experience = state.experience;
    packet->offers = village::generateOffers(state, entityId);
    // Java VillagerEntity.prepareRecipesFor: HERO_OF_THE_VILLAGE discounts
    // the first buy item by floor((0.3 + 0.0625*amp) * count), at least 1.
    {
        int heroAmp = -1;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            heroAmp = effect::amplifier(playerEffects_,
                                        effect::Id::HERO_OF_THE_VILLAGE);
        }
        if (heroAmp >= 0) {
            const double discountFrac = 0.3 + 0.0625 * heroAmp;
            for (auto& offer : packet->offers) {
                const int discount = std::max(
                    1, static_cast<int>(std::floor(
                           discountFrac * offer.buy1Count)));
                offer.buy1Count = std::max(1, offer.buy1Count - discount);
            }
        }
    }
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    if (networkHandler_) networkHandler_->sendPacket(packet);
}

void IntegratedServer::handleEntityInteract(int entityId) {
    if (!networkHandler_) return;
    advanceAnimalsToNow();
    double playerX = 0.0, playerY = 0.0, playerZ = 0.0;
    ::world::Dimension playerDim;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        playerX = playerX_; playerY = playerY_; playerZ = playerZ_;
        playerDim = playerDimension_;
    }
    const double reachSq = 8.0 * 8.0; // Java merchant reach ~4.5, generous here
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        const auto found = animals_.find(entityId);
        if (found == animals_.end() || !found->second ||
            found->second->isDead()) return;
        const auto* animal = found->second.get();
        if (animal->getDimension() != playerDim) return;
        const auto* type = animal->getType();
        if (!type || type->identifier != "minecraft:villager") return;
        const double dx = animal->getX() - playerX;
        const double dy = animal->getY() - playerY;
        const double dz = animal->getZ() - playerZ;
        if (dx * dx + dy * dy + dz * dz > reachSq) return;
        // The client sends INTERACT_AT then INTERACT for one right-click;
        // collapse them into a single merchant open like Java's interactAt
        // fallthrough.
        const auto now = std::chrono::steady_clock::now();
        auto& last = villagerInteractCooldown_[entityId];
        if (last.time_since_epoch().count() != 0 &&
            now - last < std::chrono::milliseconds(500)) return;
        last = now;
        // Java VillagerEntity.interactMob: an empty offer list (unemployed
        // "none" or nitwit) means sayNo() — the head-roll emote — and NO
        // merchant screen.
        auto& state = villagerTradeState(entityId, 0, 0, 0);
        if (village::generateOffers(state, entityId).empty()) {
            auto emote = std::make_shared<
                ::network::packet::s2c::play::EntityEmoteS2CPacket>();
            emote->entityId = entityId;
            emote->emote = "no";
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) networkHandler_->sendPacket(emote);
            return;
        }
        sendMerchantOffers(entityId, state);
    }
}

void IntegratedServer::handleMerchantTrade(int entityId, int offerIndex) {
    if (!networkHandler_) return;
    // Phase 1 (animalsMutex_): validate offer + villager state.
    {
        std::lock_guard<std::mutex> animalsLock(animalsMutex_);
        const auto found = animals_.find(entityId);
        if (found == animals_.end() || !found->second ||
            found->second->isDead()) return;
        const auto* type = found->second->getType();
        if (!type || type->identifier != "minecraft:villager") return;
        auto& state = villagerTradeState(entityId, 0, 0, 0);
        const auto offers = village::generateOffers(state, entityId);
        if (offerIndex < 0 || offerIndex >= static_cast<int>(offers.size()))
            return;
        const auto& offer = offers[offerIndex];
        if (offer.disabled()) return;
        // Item transfer is client-side: the merchant GUI escrows the buy
        // items into its trade slots (synced via SetInventorySlot) and
        // puts the sell stack on the cursor, like Java's
        // TradeOutputSlot/TraderInventory. This packet only carries the
        // completed-trade bookkeeping (uses/XP/level-up below).
        // Phase 3 (animalsMutex_): uses++, trader xp, level-up (Java
        // VillagerEntity.afterUsing -> canLevelUp -> fillRecipes).
        auto& mutableState = villagerTradeState(entityId, 0, 0, 0);
        const int levelBefore = mutableState.level;
        const int specIdx = offer.specIndex;
        if (specIdx >= 1 && specIdx <= static_cast<int>(mutableState.offerUses.size()))
            mutableState.offerUses[specIdx - 1] =
                std::min(offer.maxUses,
                         mutableState.offerUses[specIdx - 1] + 1);
        mutableState.experience += offer.experience;
        while (village::canLevelUp(mutableState.level) &&
               mutableState.experience >=
                   village::upperLevelExperience(mutableState.level)) {
            // Grow the uses table for the new level's specs, preserving
            // counts by ordinal (lower levels' specs come first).
            const auto oldUses = mutableState.offerUses;
            mutableState.level++;
            mutableState.offerUses.assign(
                village::offerUsesSize(mutableState.profession,
                                       mutableState.level), 0);
            const std::size_t keep =
                std::min(oldUses.size(), mutableState.offerUses.size());
            std::copy(oldUses.begin(), oldUses.begin() + keep,
                      mutableState.offerUses.begin());
        }
        sendMerchantOffers(entityId, mutableState);
        // Level-up changes the profession_level badge layer — re-sync skin.
        if (mutableState.level != levelBefore) sendVillagerVariant(entityId);
        // Java MerchantEntity.afterUsing: the player gains 3-6 XP per
        // trade, +5 more when the villager levels up.
        std::mt19937 xpRng(std::random_device{}());
        std::uniform_int_distribution<int> xpRoll(3, 6);
        int playerXp = xpRoll(xpRng);
        if (mutableState.level > levelBefore) playerXp += 5;
        addExperience(static_cast<float>(playerXp));
    }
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

void IntegratedServer::explodeAt(double x, double y, double z, float power) {
    if (!serverWorld_ || !networkHandler_) return;

    // Java Explosion.collectBlocksAndDamageEntities: 16^3 ray directions
    // on the cube shell; each ray carries power h that drains 0.225 per
    // 0.3-block step plus (blastResistance + 0.3) * 0.3 for every solid
    // block it passes through. Blocks are collected while h > 0, so
    // obsidian/anvils stop the ray and shield everything behind them.
    std::unordered_set<std::uint64_t> affected;
    std::mt19937 rng(std::random_device{}());
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    auto isAirName = [](const std::string& n) {
        return n == "minecraft:air" || n == "minecraft:cave_air" ||
               n == "minecraft:void_air";
    };
    for (int j = 0; j < 16; ++j) {
        for (int k = 0; k < 16; ++k) {
            for (int l = 0; l < 16; ++l) {
                // Interior directions are skipped — only the cube shell.
                if (j != 0 && j != 15 && k != 0 && k != 15 &&
                    l != 0 && l != 15) continue;
                double d = static_cast<double>(j) / 15.0 * 2.0 - 1.0;
                double e = static_cast<double>(k) / 15.0 * 2.0 - 1.0;
                double f = static_cast<double>(l) / 15.0 * 2.0 - 1.0;
                const double len = std::sqrt(d * d + e * e + f * f);
                d /= len; e /= len; f /= len;
                double m = x, n = y, o = z;
                float h = power * (0.7f + unit(rng) * 0.6f);
                while (h > 0.0f) {
                    const int bx = static_cast<int>(std::floor(m));
                    const int by = static_cast<int>(std::floor(n));
                    const int bz = static_cast<int>(std::floor(o));
                    const std::uint16_t id = serverWorld_->getBlock(bx, by, bz);
                    const auto& def = block::Blocks::fromRawId(id);
                    const bool air = isAirName(def.name);
                    if (!air || def.fluid) {
                        // Java takes max(block, fluid) blast resistance;
                        // our fluids all report 100 like Water/LavaFluid.
                        const float q = def.fluid
                            ? 100.0f
                            : block::Blocks::getBlastResistance(id);
                        h -= (q + 0.3f) * 0.3f;
                    }
                    if (h > 0.0f && !air) {
                        // 21 bits per axis, biased by 2^20 so negative
                        // coordinates pack losslessly.
                        constexpr std::int64_t kBias = 1LL << 20;
                        affected.insert(
                            ((static_cast<std::uint64_t>(
                                  static_cast<std::int64_t>(bx) + kBias)) << 42) |
                            ((static_cast<std::uint64_t>(
                                  static_cast<std::int64_t>(by) + kBias)) << 21) |
                            static_cast<std::uint64_t>(
                                static_cast<std::int64_t>(bz) + kBias));
                    }
                    m += d * 0.3;
                    n += e * 0.3;
                    o += f * 0.3;
                    h -= 0.225f;
                }
            }
        }
    }

    // Destroy the collected set. Bed halves come down in pairs like
    // Java's BedBlock.onStateReplaced.
    auto removeBedPartner = [&](int bx, int by, int bz) {
        const std::uint16_t id = serverWorld_->getBlock(bx, by, bz);
        const std::string& name = block::Blocks::fromRawId(id).name;
        if (name.size() < 4 ||
            name.compare(name.size() - 4, 4, "_bed") != 0) return;
        const std::string key = block::Blocks::stateKeyOf(
            static_cast<block::BlockId>(id));
        std::string facing = "south", part = "foot";
        std::size_t start = 0;
        while (start <= key.size()) {
            const auto semi = key.find(';', start);
            const std::string kv = key.substr(
                start, semi == std::string::npos ? std::string::npos
                                                 : semi - start);
            const auto eq = kv.find('=');
            if (eq != std::string::npos) {
                if (kv.substr(0, eq) == "facing") facing = kv.substr(eq + 1);
                if (kv.substr(0, eq) == "part") part = kv.substr(eq + 1);
            }
            if (semi == std::string::npos) break;
            start = semi + 1;
        }
        int ox = 0, oz = 0;
        if (facing == "north") oz = -1;
        else if (facing == "south") oz = 1;
        else if (facing == "west") ox = -1;
        else ox = 1;
        const bool head = part == "head";
        const int px = bx + (head ? -ox : ox);
        const int pz = bz + (head ? -oz : oz);
        const std::uint16_t pid = serverWorld_->getBlock(px, by, pz);
        if (block::Blocks::fromRawId(pid).name == name) {
            serverWorld_->setBlock(px, by, pz, 0);
            sendBlockUpdate(px, by, pz, 0, playerDimension_);
        }
    };
    constexpr std::int64_t kBias = 1LL << 20;
    for (const std::uint64_t key : affected) {
        const int wx = static_cast<int>(
            static_cast<std::int64_t>(key >> 42) - kBias);
        const int wy = static_cast<int>(
            static_cast<std::int64_t>((key >> 21) & 0x1FFFFF) - kBias);
        const int wz = static_cast<int>(
            static_cast<std::int64_t>(key & 0x1FFFFF) - kBias);
        const std::uint16_t id = serverWorld_->getBlock(wx, wy, wz);
        const std::string& name = block::Blocks::fromRawId(id).name;
        if (name == "minecraft:air" || name == "minecraft:cave_air" ||
            name == "minecraft:void_air") continue;
        serverWorld_->setBlock(wx, wy, wz, 0);
        sendBlockUpdate(wx, wy, wz, 0, playerDimension_);
        removeBedPartner(wx, wy, wz);
    }

    // Java Explosion.collectBlocksAndDamageEntities: exposure is a raycast
    // from the blast to the entity. Approximate it by sampling the segment
    // and rejecting lines that pass through a solid block.
    const double blastRadius = static_cast<double>(power) * 2.0;
    const auto explosionExposure = [&](double tx, double ty, double tz) {
        if (!serverWorld_) return 0.0;
        const double ex = tx - x;
        const double ey = ty - y;
        const double ez = tz - z;
        const double dist = std::sqrt(ex * ex + ey * ey + ez * ez);
        if (dist < 1.0e-4) return 1.0;
        const int steps = std::max(1, static_cast<int>(std::ceil(dist / 0.25)));
        for (int i = 1; i < steps; ++i) {
            const double t = static_cast<double>(i) / steps;
            const int bx = static_cast<int>(std::floor(x + ex * t));
            const int by = static_cast<int>(std::floor(y + ey * t));
            const int bz = static_cast<int>(std::floor(z + ez * t));
            const auto& def = block::Blocks::fromRawId(
                serverWorld_->getBlock(bx, by, bz));
            if (def.solid && !def.fluid) return 0.0;
        }
        return 1.0;
    };

    // Java Explosion damages every entity in the power*2 box. Damage and
    // knockback use the same (1-x)*exposure falloff as LivingEntity hits.
    std::vector<::network::packet::s2c::play::EntityDamageS2CPacket> blastDamagePackets;
    std::vector<std::tuple<std::string, double, double, double, float>> blastDeadLoot;
    {
        std::lock_guard<std::mutex> animalsLock(animalsMutex_);
        for (auto& [entityId, animal] : animals_) {
            if (!animal || animal->isDead() ||
                animal->getDimension() != playerDimension_) continue;
            const Math::Box bounds = animal->getBoundingBox();
            const double ex = (bounds.x1 + bounds.x2) * 0.5;
            const double ey = (bounds.y1 + bounds.y2) * 0.5;
            const double ez = (bounds.z1 + bounds.z2) * 0.5;
            const double edx = ex - x;
            const double edy = ey - y;
            const double edz = ez - z;
            const double dist = std::sqrt(edx * edx + edy * edy + edz * edz);
            const double norm = dist / blastRadius;
            if (norm > 1.0) continue;
            const double exposure = explosionExposure(ex, ey, ez);
            const double ad = (1.0 - norm) * exposure;
            if (ad <= 0.0) continue;
            const int damage = static_cast<int>(
                ((ad * ad + ad) * 0.5) * 7.0 * blastRadius + 1.0);
            const bool animalIsDragon =
                animal->getType() &&
                animal->getType()->identifier == "minecraft:ender_dragon";
            if (damage <= 0 ||
                (animalIsDragon
                     ? !damageDragonEntity(entityId, *animal,
                                           static_cast<float>(damage),
                                           server::EnderDragonBrain::
                                               DamageKind::kExplosion,
                                           ex, ey, ez)
                     : !animal->damage(static_cast<float>(damage))))
                continue;
            const double inv = dist > 1.0e-4 ? 1.0 / dist : 0.0;
            animal->setVelocity(animal->getVelocityX() + edx * inv * ad,
                                animal->getVelocityY() + edy * inv * ad,
                                animal->getVelocityZ() + edz * inv * ad);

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
            packet.damage = static_cast<float>(damage);
            packet.fireTicks = animal->getBurnTicks();
            blastDamagePackets.push_back(packet);
            if (animal->isDead()) {
                if (const auto* type = animal->getType()) {
                    blastDeadLoot.emplace_back(type->identifier,
                                               animal->getX(),
                                               animal->getY() + 0.5,
                                               animal->getZ(),
                                               mobExperiencePoints(*type));
                }
            }
        }
    }
    for (const auto& packet : blastDamagePackets) {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(
            std::make_shared<::network::packet::s2c::play::EntityDamageS2CPacket>(packet));
    }
    for (const auto& [name, lx, ly, lz, xp] : blastDeadLoot) {
        dropEntityLoot(name, lx, ly, lz);
        if (xp > 0.0f) addExperience(xp);
    }

    // Java Explosion damages the player with the same exposure falloff;
    // creative/spectator players are invulnerable but still get pushed.
    double px = 0.0, py = 0.0, pz = 0.0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_;
        py = playerY_;
        pz = playerZ_;
    }
    const double feetDist = std::sqrt(
        (px - x) * (px - x) + (py - y) * (py - y) + (pz - z) * (pz - z));
    const double feetNorm = feetDist / blastRadius;
    double velX = 0.0f, velY = 0.0f, velZ = 0.0f;
    if (feetNorm <= 1.0) {
        // Direction is measured to the eye position like Java's LivingEntity
        // knockback vector (entity.y + standingEyeHeight).
        const double eyeX = px;
        const double eyeY = py + 1.62;
        const double eyeZ = pz;
        const double ex = eyeX - x;
        const double ey = eyeY - y;
        const double ez = eyeZ - z;
        const double eyeDist = std::sqrt(ex * ex + ey * ey + ez * ez);
        const double exposure = explosionExposure(eyeX, eyeY, eyeZ);
        const double ad = (1.0 - feetNorm) * exposure;
        if (eyeDist > 1.0e-4 && ad > 0.0) {
            velX = static_cast<float>(ex / eyeDist * ad);
            velY = static_cast<float>(ey / eyeDist * ad);
            velZ = static_cast<float>(ez / eyeDist * ad);
        }
        if (saveGameMode_ != "creative" && saveGameMode_ != "spectator" && ad > 0.0) {
            const int damage = static_cast<int>(
                ((ad * ad + ad) * 0.5) * 7.0 * blastRadius + 1.0);
            if (damage > 0) {
                {
                    std::lock_guard<std::mutex> lock(playerStateMutex_);
                    damagePlayerLocked(static_cast<float>(damage), true, true,
                                       PlayerDamageKind::kExplosion);
                }
                syncVitalsIfChanged();
            }
        }
    }

    auto packet = std::make_shared<::network::packet::s2c::play::ExplosionS2CPacket>();
    packet->x = static_cast<float>(x);
    packet->y = static_cast<float>(y);
    packet->z = static_cast<float>(z);
    packet->radius = power;
    packet->playerVelocityX = velX;
    packet->playerVelocityY = velY;
    packet->playerVelocityZ = velZ;
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}

std::uint32_t IntegratedServer::armTeleportConfirm() {
    std::lock_guard<std::mutex> lock(playerStateMutex_);
    const std::uint32_t id = nextTeleportId_++;
    awaitingTeleportId_ = static_cast<std::int32_t>(id);
    awaitingTeleportAt_ = std::chrono::steady_clock::now();
    return id;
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
        // Java ServerGamePacketListenerImpl: while a teleport awaits the
        // client's TeleportConfirm, movement packets are ignored — in-flight
        // pre-teleport moves would otherwise overwrite the authoritative
        // position and the collision check could rubber-band the player
        // back to the old spot. Timeout guards a lost confirm.
        if (awaitingTeleportId_ >= 0) {
            if (std::chrono::steady_clock::now() - awaitingTeleportAt_ <
                std::chrono::seconds(10)) {
                return;
            }
            awaitingTeleportId_ = -1;
        }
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
            correction->teleportId = armTeleportConfirm();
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
    // Java LivingEntity.travel: SLOW_FALLING zeroes fallDistance every
    // tick while descending, so slow-falling falls deal no damage.
    bool slowFalling = false;
    bool levitating = false;
    int jumpBoostAmp = -1;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        slowFalling = effect::has(playerEffects_, effect::Id::SLOW_FALLING);
        levitating = effect::has(playerEffects_, effect::Id::LEVITATION);
        jumpBoostAmp =
            effect::amplifier(playerEffects_, effect::Id::JUMP_BOOST);
    }
    if (!onGround) {
        if (y < oldY) {
            // Java LivingEntity.travel: LEVITATION zeroes fallDistance
            // every tick just like SLOW_FALLING.
            if (slowFalling || levitating) fallDistance_ = 0.0;
            else fallDistance_ += oldY - y;
        }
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
        // Java LivingEntity.handleFallDamage: safe distance is 3 blocks
        // plus (jumpBoostAmp+1) — JUMP_BOOST softens falls directly.
        const double safeFall =
            3.0 + (jumpBoostAmp >= 0 ? jumpBoostAmp + 1 : 0);
        const double fallDamage = fall - safeFall;
        if (!inWater && fallDamage > 0.0 && saveGameMode_ != "creative" &&
            saveGameMode_ != "spectator") {
            float damage = static_cast<float>(std::ceil(fallDamage));
            {
                std::lock_guard<std::mutex> lock(playerStateMutex_);
                if (playerVitals_.health > 0.0f) {
                    damagePlayerLocked(damage, true, true,
                                       PlayerDamageKind::kFall);
                }
            }
            syncVitalsIfChanged();
        }
    }
    (void)wasOnGround;

    // Java FrostWalkerEnchantment: onGround entities freeze surface water
    // around their feet into frosted ice (melt scheduled via block ticks).
    if (onGround && serverWorld_) applyFrostWalker(x, y, z);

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
        packet->teleportId = armTeleportConfirm();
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
        const bool isCrystal = def->identifier == "minecraft:ender_crystal";
        const bool showBottom = isCrystal &&
            crystalShowBottom(dimension, x, y, z);
        {
            std::lock_guard<std::mutex> lock(animalsMutex_);
            // Summoned ids start above the natural-spawn hash range and
            // skip any id already in use.
            entityId = 2000000000;
            while (animals_.find(entityId) != animals_.end()) ++entityId;
            std::shared_ptr<entity::PassiveAnimalEntity> animal;
            if (isCrystal) {
                auto crystal = std::make_shared<entity::EndCrystalEntity>(
                    typeId, entityId, x, y, z);
                crystal->setShowBottom(showBottom);
                animal = std::move(crystal);
            } else {
                animal = std::make_shared<entity::PassiveAnimalEntity>(
                    typeId, entityId, x, y, z);
            }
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
        packet->showBottom = showBottom;
        {
            std::lock_guard<std::mutex> sendLock(networkSendMutex_);
            if (networkHandler_) networkHandler_->sendPacket(packet);
        }
        return true;
    };
    source.setDifficulty = [this](int difficulty) {
        difficulty_.store(std::clamp(difficulty, 0, 3));
    };
    source.getDifficulty = [this]() { return difficulty_.load(); };
    source.applyStatusEffect = [this](effect::Id id, int amplifier,
                                      int durationTicks,
                                      std::string& outMessage) {
        return applyPlayerEffect(id, amplifier, durationTicks, outMessage);
    };
    source.clearStatusEffect = [this](effect::Id id) {
        return clearPlayerEffect(id);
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
    // The End dragon fight is initialized in loadPersistedEntities,
    // after saved entities are restored — running it here would race the
    // entity load and spawn a duplicate dragon / regenerate the fountain.
}

void IntegratedServer::loadSavedInventory(const ::world::SavedPlayerPosition& saved) {
    // unique_lock (not lock_guard) so the inventory mutex can be released
    // before the sync sends — sendEffectsUpdate takes playerStateMutex_,
    // and damage paths take it in the opposite order (playerState ->
    // inventory via reduceDamageByArmor).
    std::unique_lock<std::mutex> lock(inventoryMutex_);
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
        inventory::ItemStack stack(itemId, item.count, item.damage);
        stack.customName = item.customName;
        enchantment::decodeEnchants(stack, item.enchants);
        stack.bookPages = inventory::decodeBookPages(item.bookPages);
        stack.bookTitle = item.bookTitle;
        stack.bookAuthor = item.bookAuthor;
        stack.bookGeneration = item.bookGeneration;
        playerInventory_.setSlotByIndex(item.slot, stack);
    }
    playerInventory_.setSelectedSlot(
        std::clamp(saved.selectedSlot, 0, inventory::PlayerInventory::HOTBAR_SIZE - 1));
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        experienceProgress_ = saved.experienceProgress;
        experienceLevel_ = saved.experienceLevel;
        totalExperience_ = saved.totalExperience;
        // Java player NBT vitals + ActiveEffects restoration.
        playerVitals_.health = std::max(0.0f, saved.health);
        playerVitals_.air = std::clamp(saved.air, 0, 300);
        playerVitals_.foodLevel = std::clamp(saved.foodLevel, 0, 20);
        playerVitals_.saturation = std::max(0.0f, saved.saturation);
        exhaustionLevel_ = std::max(0.0f, saved.foodExhaustionLevel);
        playerFireTicks_ = std::max(0, saved.fireTicks);
        absorptionAmount_ = std::max(0.0f, saved.absorptionAmount);
        effect::clear(playerEffects_);
        for (const auto& e : saved.activeEffects) {
            const auto id = static_cast<effect::Id>(e.id);
            if (effect::name(id).empty() ||
                effect::name(id) == "unknown" ||
                effect::isInstant(id)) continue;
            playerEffects_.push_back(
                {id, e.amplifier, e.durationTicks,
                 e.durationTicks > 0 ? e.durationTicks : 0});
        }
        // Recompute attribute bonuses granted by restored effects
        // (absorption hearts / health boost max health).
        absorptionBonus_ = 0.0f;
        maxHealthBonus_ = 0.0f;
        for (const auto& e : playerEffects_) {
            if (e.id == effect::Id::ABSORPTION)
                absorptionBonus_ += 4.0f * (e.amplifier + 1);
            else if (e.id == effect::Id::HEALTH_BOOST)
                maxHealthBonus_ += 4.0f * (e.amplifier + 1);
        }
        playerVitals_.maxHealth = 20.0f + maxHealthBonus_;
        playerVitals_.health =
            std::min(playerVitals_.health, playerVitals_.maxHealth);
        absorptionAmount_ =
            std::min(absorptionAmount_, absorptionBonus_);
        effectsDirty_ = true;
    }
    lock.unlock();
    sendExperienceUpdate();
    sendEffectsUpdate();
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
                if (!type || type->identifier.empty() ||
                    type->identifier == "minecraft:small_fireball") continue;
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
                if (type->identifier == "minecraft:villager") {
                    const auto tit = villagerTrades_.find(id);
                    if (tit != villagerTrades_.end()) {
                        const auto& vs = tit->second;
                        saved.villager = true;
                        saved.villagerType = static_cast<int>(vs.type);
                        saved.villagerProfession =
                            static_cast<int>(vs.profession);
                        saved.villagerLevel = vs.level;
                        saved.villagerExperience = vs.experience;
                        saved.villagerOfferUses = vs.offerUses;
                    }
                }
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
    savePersistedChests();
    savePersistedFurnaces();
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
    std::vector<std::pair<int, std::string>> villagerVariants;

    for (const auto dimension : {
            ::world::Dimension::Overworld, ::world::Dimension::Nether,
            ::world::Dimension::End}) {
        for (const ::world::SavedEntity& saved : handler->loadEntities(dimension)) {
            const double dx = saved.x - px, dz = saved.z - pz;
            // Java's dragon/crystals have boss-scale tracking — always
            // spawn them for the player's dimension regardless of range.
            const bool fightEntity =
                saved.identifier == "minecraft:ender_dragon" ||
                saved.identifier == "minecraft:ender_crystal";
            const bool nearPlayer = dimension == playerDim &&
                (fightEntity || dx * dx + dz * dz <= spawnRadiusSquared);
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
            const bool isCrystal = saved.identifier == "minecraft:ender_crystal";
            const bool showBottom = isCrystal &&
                crystalShowBottom(dimension, saved.x, saved.y, saved.z);
            std::shared_ptr<entity::PassiveAnimalEntity> animal;
            if (isCrystal) {
                auto crystal = std::make_shared<entity::EndCrystalEntity>(
                    typeId, saved.id, saved.x, saved.y, saved.z);
                crystal->setShowBottom(showBottom);
                animal = std::move(crystal);
            } else {
                animal = std::make_shared<entity::PassiveAnimalEntity>(
                    typeId, saved.id, saved.x, saved.y, saved.z);
            }
            animal->setDimension(dimension);
            animal->setPosition(saved.x, saved.y, saved.z, saved.yaw, saved.pitch);
            if (saved.health >= 0.0f) animal->setHealth(saved.health);
            {
                std::lock_guard<std::mutex> lock(animalsMutex_);
                animals_.emplace(saved.id, std::move(animal));
                if (saved.villager) {
                    village::VillagerTradeState vs;
                    vs.type = static_cast<village::VillagerType>(
                        std::clamp(saved.villagerType, 0, 6));
                    vs.profession = static_cast<village::VillagerProfession>(
                        std::clamp(saved.villagerProfession, 0, 14));
                    vs.level = std::clamp(saved.villagerLevel, 1,
                                          village::kVillagerMaxLevel);
                    vs.experience = std::max(0, saved.villagerExperience);
                    vs.offerUses = saved.villagerOfferUses;
                    if (vs.offerUses.empty())
                        vs.offerUses.assign(village::offerUsesSize(
                            vs.profession, vs.level), 0);
                    villagerTrades_.emplace(saved.id, std::move(vs));
                    if (nearPlayer) {
                        const auto& vs = villagerTrades_.at(saved.id);
                        villagerVariants.emplace_back(saved.id,
                            std::string(village::typeSkinName(vs.type)) + "/" +
                            village::professionSkinName(vs.profession) + "/" +
                            std::to_string(vs.level));
                    }
                }
            }
            if (nearPlayer) {
                auto packet = std::make_shared<
                    ::network::packet::s2c::play::EntitySpawnS2CPacket>();
                packet->id = saved.id;
                packet->x = saved.x; packet->y = saved.y; packet->z = saved.z;
                packet->entityData = typeId;
                packet->dimension = static_cast<int>(dimension);
                packet->showBottom = showBottom;
                animalPackets.push_back(std::move(packet));
            }
        }
    }
    if (!animalPackets.empty() || !itemPackets.empty() ||
        !villagerVariants.empty()) {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            for (const auto& packet : animalPackets) networkHandler_->sendPacket(packet);
            for (const auto& packet : itemPackets) networkHandler_->sendPacket(packet);
            for (const auto& [id, skin] : villagerVariants) {
                auto variant = std::make_shared<
                    ::network::packet::s2c::play::EntityVariantS2CPacket>();
                variant->entityId = id;
                variant->variant = skin;
                networkHandler_->sendPacket(variant);
            }
        }
    }
    // A restored dragon continues its fight: boss bar re-add happens in
    // ensureEndDragonFight when the player enters the End. Run it now
    // (entities are loaded) so a rejoin straight into the End doesn't
    // spawn a duplicate dragon or regenerate the fountain.
    if (playerDimension_ == ::world::Dimension::End) ensureEndDragonFight();
    loadPersistedChests();
    loadPersistedFurnaces();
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
        player.experienceProgress = experienceProgress_;
        player.experienceLevel = experienceLevel_;
        player.totalExperience = totalExperience_;
        // Java player NBT vitals + ActiveEffects persistence.
        player.health = playerVitals_.health;
        player.air = playerVitals_.air;
        player.fireTicks = playerFireTicks_;
        player.absorptionAmount = absorptionAmount_;
        player.foodLevel = playerVitals_.foodLevel;
        player.saturation = playerVitals_.saturation;
        player.foodExhaustionLevel = exhaustionLevel_;
        player.activeEffects.reserve(playerEffects_.size());
        for (const auto& e : playerEffects_) {
            if (!effect::showsIcon(static_cast<effect::Id>(e.id))) continue;
            player.activeEffects.push_back(
                {static_cast<int>(e.id), e.amplifier, e.durationTicks,
                 e.maxDurationTicks});
        }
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
            item.damage = stack.damage;
            item.customName = stack.customName;
            item.enchants = enchantment::encodeEnchants(stack);
            item.bookPages = inventory::encodeBookPages(stack.bookPages);
            item.bookTitle = stack.bookTitle;
            item.bookAuthor = stack.bookAuthor;
            item.bookGeneration = stack.bookGeneration;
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
        saveSpawnX_, saveSpawnY_, saveSpawnZ_, {}, nullptr,
        difficulty_.load()) && success;
    // Persist every live entity per dimension (Java entities/ region
    // files), alongside the chunk and player data.
    savePersistedEntities();
    if (!savePlayerUuid_.empty()) {
        success = saveHandler_->savePlayerData(savePlayerUuid_, player) && success;
    }
    if (!success) ::util::Logger::error("Server", "IntegratedServer: autosave failed");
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
                    dragonMinds_.erase(animal->first);
                    sendDragonBossBarRemove();   // EnderDragonFight.bossEvent end
                    // Java EnderDragonEntity drops 12000 XP on the first
                    // kill and 500 on respawned dragons (experienceReward);
                    // the egg also only seats on the FIRST kill
                    // (EnderDragonFight.previouslyKilled).
                    const bool firstKill = !dragonKilledBefore_;
                    addExperience(firstKill ? 12000.0f : 500.0f);
                    dragonKilledBefore_ = true;
                    generateEndFountain(true);   // EnderDragonFight.dragonKilled
                    generateEndGateway();      // -> generateNewEndGateway
                    if (firstKill && endFountainPosY_ > 0 && endWorld_) {
                        const int eggY = endFountainPosY_ + 4;
                        const std::uint16_t eggId = static_cast<std::uint16_t>(
                            block::Blocks::fromName("minecraft:dragon_egg").id);
                        if (endWorld_->setBlock(0, eggY, 0, eggId))
                            sendBlockUpdate(0, eggY, 0, eggId,
                                            ::world::Dimension::End);
                    }
                }
            }
            pendingEntityDespawns_.push_back(animal->first);
            villagerTrades_.erase(animal->first);
            villagerInteractCooldown_.erase(animal->first);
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
            const auto& def = block::Blocks::fromRawId(
                serverWorld_->getBlock(bx, by, bz));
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
    animalContext.hurtPlayer = [this](float amount, int attackerId) {
        float healthDamage = 0.0f;
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            healthDamage = damagePlayerLocked(amount);
        }
        syncVitalsIfChanged();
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
    animalContext.getSlipperiness = [this](const Math::Box& box) -> float {
        if (!serverWorld_) return 0.6f;
        const double centerX = (box.x1 + box.x2) * 0.5;
        const double centerZ = (box.z1 + box.z2) * 0.5;
        const int blockY = static_cast<int>(std::floor(box.y1)) - 1;
        return block::Blocks::fromRawId(serverWorld_->getBlock(
            static_cast<int>(std::floor(centerX)), blockY,
            static_cast<int>(std::floor(centerZ)))).slipperiness;
    };
    // Java MobEntity.checkDespawn: monsters despawn only while their
    // chunk is entity-ticking — instantly beyond 128 blocks from the
    // player, or with a 1/800 chance per tick between 32 and 128 blocks.
    // Animals and the dragon/crystals never despawn.
    std::vector<int> despawnNow;
    std::mt19937 despawnRng(std::random_device{}());
    std::uniform_int_distribution<int> despawnRoll(0, 799);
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
            // Fireballs are projectiles: they must keep flying even when
            // they leave the 2-chunk entity-tick radius mid-flight.
            const bool isFireball = type &&
                (type->identifier == "minecraft:small_fireball" ||
                 type->identifier == "minecraft:dragon_fireball");
            // The dragon always ticks while the player is in the End —
            // it orbits the origin far from the (100,0) arrival point.
            if (!isDragon && !isFireball &&
                (std::abs(animalChunkX - playerChunkX) > tickChunkRadius ||
                 std::abs(animalChunkZ - playerChunkZ) > tickChunkRadius)) continue;
            if (isDragon) {
                tickEnderDragon(entityId, *animal);
                continue;
            }
            if (type && type->category == entity::EntityTypeDefinition::Category::Monster &&
                type->identifier != "minecraft:ender_dragon" &&
                type->identifier != "minecraft:ender_crystal" &&
                type->identifier != "minecraft:small_fireball") {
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
        auto fireball = std::make_shared<entity::FireballEntity>(
            shot.typeId, fireballId, shot.x, shot.y, shot.z);
        fireball->setDimension(shot.dimension);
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
        animals_.emplace(fireballId, std::move(fireball));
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
            world->tickBlockTicks();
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
        tickStatusEffects();
        tickWorldTime();
        tickDroppedItems();
        tickMobSpawners();
        tickPressurePlates();
        tickFurnaces();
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

void IntegratedServer::dropBlockLoot(std::uint16_t blockState, double x, double y, double z,
                                     const inventory::ItemStack* tool) {
    const auto& def = block::Blocks::fromRawId(blockState);
    if (def.name.empty() || def.name == "minecraft:air") return;
    std::string shortName = def.name.substr(def.name.find(':') + 1);
    const int silkTouch =
        tool ? enchantment::effectiveLevel(*tool, enchantment::SILK_TOUCH) : 0;
    const int fortune =
        tool ? enchantment::effectiveLevel(*tool, enchantment::FORTUNE) : 0;
    // Java silk_touch loot condition: the block drops itself instead of
    // its processed loot (ore -> ore block, stone -> stone not cobble).
    if (silkTouch > 0) {
        for (const auto& itemDef : inventory::ItemRegistry::all()) {
            if (itemDef.block == def.name) {
                dropItemStack(itemDef.id, 1, x, y, z);
                return;
            }
        }
        // No block item (e.g. torch): fall through to the normal table.
    }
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
    static thread_local std::mt19937 rng(std::random_device{}());
    for (auto drop : drops) {
        // Java ApplyBonusLootFunction ore_drops (fortune): multiplier
        // 1 + max(0, rand(level+2)-1) per drop entry.
        if (fortune > 0) {
            const int bonus = static_cast<int>(rng() % (fortune + 2)) - 1;
            drop.count *= std::max(0, bonus) + 1;
        }
        dropItemStack(drop.itemId, drop.count, x, y, z);
    }
}

void IntegratedServer::triggerThorns(int attackerId) {
    // Java ThornsEnchantment.onUserDamaged: needs THORNS on any armor
    // piece; every damaging hit wears a random thorns piece (3 on a
    // reflect proc, else 1). Reflect: p = 0.15*level, damage
    // level>10 ? level-10 : 1+rand(4).
    int thornsLevel = 0;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        thornsLevel = enchantment::equipmentLevel(
            playerInventory_, enchantment::THORNS);
        if (thornsLevel <= 0) return;
        static thread_local std::mt19937 rng(std::random_device{}());
        const bool proc =
            std::uniform_real_distribution<float>(0.0f, 1.0f)(rng) <
            0.15f * static_cast<float>(thornsLevel);
        // Pick a random armor piece that actually has thorns.
        std::vector<int> candidates;
        for (int i = 0; i < inventory::PlayerInventory::ARMOR_SIZE; ++i) {
            if (enchantment::effectiveLevel(
                    playerInventory_.armor[i], enchantment::THORNS) > 0)
                candidates.push_back(i);
        }
        if (!candidates.empty()) {
            std::uniform_int_distribution<int> pick(
                0, static_cast<int>(candidates.size()) - 1);
            inventory::ItemStack& piece =
                playerInventory_.armor[candidates[pick(rng)]];
            const int wear = proc ? 3 : 1;
            const int maxD = inventory::itemMaxDamage(piece.item);
            if (maxD > 0) {
                piece.damage += wear;
                if (piece.damage >= maxD) piece = inventory::ItemStack();
            }
        }
        // Reflect damage to the attacker (animals_ is locked by caller).
        if (proc && attackerId >= 0) {
            const auto it = animals_.find(attackerId);
            if (it != animals_.end() && it->second && !it->second->isDead()) {
                const int dmg = thornsLevel > 10
                    ? thornsLevel - 10
                    : 1 + static_cast<int>(rng() % 4);
                it->second->damage(static_cast<float>(dmg));
            }
        }
    }
}

void IntegratedServer::applyFrostWalker(double x, double y, double z) {
    // Java FrostWalkerEnchantment.freezeWater: onGround entities freeze
    // water source blocks around their feet into frosted ice, radius
    // min(16, 2+level), melting again after 60-120 ticks. We drop the
    // strict onGround gate (our flag lags while swimming) but keep the
    // "air above" check, which limits freezing to the surface layer.
    if (!serverWorld_) return;
    int level = 0;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        level = enchantment::equipmentLevel(
            playerInventory_, enchantment::FROST_WALKER);
    }
    if (level <= 0) return;
    const int radius = std::min(16, 2 + level);
    const int feetX = static_cast<int>(std::floor(x));
    const int feetY = static_cast<int>(std::floor(y));
    const int feetZ = static_cast<int>(std::floor(z));
    const std::uint16_t waterId = static_cast<std::uint16_t>(
        block::Blocks::fromName("minecraft:water").id);
    const std::uint16_t frostId = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:frosted_ice",
                               {{"age", "0"}}));
    if (waterId == 0 || frostId == 0) return;
    static thread_local std::mt19937 rng(std::random_device{}());
    for (int dx = -radius; dx <= radius; ++dx) {
        for (int dz = -radius; dz <= radius; ++dz) {
            if (dx * dx + dz * dz > radius * radius) continue;
            for (int cy = feetY - 1; cy <= feetY; ++cy) {
                const int cx = feetX + dx;
                const int cz = feetZ + dz;
                if (serverWorld_->getBlock(cx, cy, cz) != waterId) continue;
                // Only exposed surface water: the cell above must be air.
                if (serverWorld_->getBlock(cx, cy + 1, cz) != 0) continue;
                if (!serverWorld_->setBlock(cx, cy, cz, frostId)) continue;
                sendBlockUpdate(cx, cy, cz, frostId, playerDimension_);
                serverWorld_->scheduleBlockTick(
                    cx, cy, cz, 60 + static_cast<int>(rng() % 61));
            }
        }
    }
}

void IntegratedServer::dropEntityLoot(const std::string& entityName, double x, double y, double z,
                                      int lootingLevel) {
    static thread_local std::mt19937 rng(std::random_device{}());
    for (auto drop : ::world::LootTables::rollForEntity(entityName)) {
        // Java ApplyBonusLootFunction uniform_bonus_count (looting):
        // count += rand(0..level).
        if (lootingLevel > 0)
            drop.count += static_cast<int>(rng() % (lootingLevel + 1));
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
    // spawnCount 4, maxNearbyEntities 6, delay 200..800 ticks. Each
    // spawner's "mob" state picks the entity (Java uses block-entity
    // NBT); legacy stateless spawners fall back to the dimension mob.
    const std::string fallbackMob =
        dimension == ::world::Dimension::Nether ? "zombie_pigman"
              : dimension == ::world::Dimension::End ? "enderman"
                                                    : "silverfish";
    // All block ids named minecraft:spawner (base + mob variants).
    std::unordered_set<std::uint16_t> spawnerIds;
    for (const auto& entry : block::Blocks::registry().entries()) {
        if (entry.value.name == "minecraft:spawner")
            spawnerIds.insert(entry.rawId);
    }
    if (spawnerIds.empty()) return;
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
                const std::uint16_t spawnerRaw = world->getBlock(bx, by, bz);
                if (spawnerIds.count(spawnerRaw) == 0) continue;

                // Read the spawner's mob state ("mob=blaze" etc.); empty
                // for the stateless base block -> dimension fallback.
                std::string mob = fallbackMob;
                const std::string stateKey = block::Blocks::stateKeyOf(
                    static_cast<block::BlockId>(spawnerRaw));
                const std::size_t mobPos = stateKey.find("mob=");
                if (mobPos != std::string::npos) {
                    mob = stateKey.substr(mobPos + 4);
                    const std::size_t semi = mob.find(';');
                    if (semi != std::string::npos) mob.resize(semi);
                }
                const int typeId = entity::EntityTypes::idForIdentifier(
                    "minecraft:" + mob);
                if (typeId < 0) continue;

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
                    // Flying types (Java's blaze) materialize inside the
                    // spawner cage: centered on the block, hovering just
                    // off its top face — the spawner block itself is a
                    // solid cube, so feet start at by+1.
                    const auto* typeDef = entity::EntityTypes::byId(typeId);
                    double spawnX = 0.0, spawnY = 0.0, spawnZ = 0.0;
                    if (typeDef && typeDef->flying) {
                        spawnX = bx + 0.5 + (rng.nextDouble() - 0.5) * 0.3;
                        spawnY = by + 1.0 + rng.nextDouble() * 0.3;
                        spawnZ = bz + 0.5 + (rng.nextDouble() - 0.5) * 0.3;
                        const double halfWidth = typeDef->width * 0.5;
                        if (world->collides(Math::Box(
                                spawnX - halfWidth, spawnY, spawnZ - halfWidth,
                                spawnX + halfWidth, spawnY + typeDef->height,
                                spawnZ + halfWidth)))
                            continue;
                    } else {
                        const int sx = bx + rng.nextInt(9) - 4;
                        const int sy = by + rng.nextInt(9) - 4;
                        const int sz = bz + rng.nextInt(9) - 4;
                        const auto solid = [&](int x, int y, int z) {
                            return block::Blocks::fromRawId(world->getBlock(x, y, z)).solid;
                        };
                        if (solid(sx, sy, sz) || solid(sx, sy + 1, sz)) continue;
                        if (world->getBlock(sx, sy - 1, sz) == 0) continue;
                        spawnX = sx + 0.5;
                        spawnY = sy;
                        spawnZ = sz + 0.5;
                    }
                    std::int32_t entityId = 0;
                    {
                        std::lock_guard<std::mutex> lock(animalsMutex_);
                        entityId = 2000000000;
                        while (animals_.find(entityId) != animals_.end()) ++entityId;
                        auto animal = std::make_shared<entity::PassiveAnimalEntity>(
                            typeId, entityId, spawnX, spawnY, spawnZ);
                        animal->setDimension(dimension);
                        animals_.emplace(entityId, std::move(animal));
                    }
                    auto packet = std::make_shared<
                        ::network::packet::s2c::play::EntitySpawnS2CPacket>();
                    packet->id = entityId;
                    packet->x = spawnX;
                    packet->y = spawnY;
                    packet->z = spawnZ;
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

// ---- Chest containers -------------------------------------------------

void IntegratedServer::openChest(::world::Dimension dimension, int x, int y,
                                 int z) {
    const int dimInt = static_cast<int>(dimension);
    const auto key = std::make_tuple(dimInt, x, y, z);
    std::array<inventory::ItemStack, 27> snapshot;
    {
        std::lock_guard<std::mutex> lock(chestMutex_);
        ChestData& data = chests_[key];
        if (data.lootTable.empty())
            data.lootTable = ::world::ChestLoot::lookup(dimInt, x, y, z);
        // Java ChestBlockEntity.unpackLoot: roll the recorded loot table
        // once, on first open, then keep the result.
        if (!data.lootTable.empty() && !data.lootRolled) {
            data.lootRolled = true;
            for (const ::world::LootDrop& drop :
                 ::world::LootTables::roll(data.lootTable)) {
                if (drop.itemId <= 0 || drop.count <= 0) continue;
                bool placed = false;
                for (auto& slot : data.items) {
                    if (!slot.isEmpty() && slot.item == drop.itemId &&
                        slot.count + drop.count <= slot.getMaxCount()) {
                        slot.count += drop.count;
                        placed = true;
                        break;
                    }
                }
                if (placed) continue;
                for (auto& slot : data.items) {
                    if (slot.isEmpty()) {
                        slot.item = drop.itemId;
                        slot.count = std::min(drop.count, slot.getMaxCount());
                        placed = true;
                        break;
                    }
                }
                // Overflow past 27 stacks is dropped (Java spills to world).
                (void)placed;
            }
        }
        snapshot = data.items;
        openChestKey_ = key;
    }

    auto packet = std::make_shared<OpenChestS2CPacket>();
    packet->blockX = x;
    packet->blockY = y;
    packet->blockZ = z;
    packet->items.assign(snapshot.begin(), snapshot.end());
    {
        std::lock_guard<std::mutex> lock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
}

void IntegratedServer::handleSetChestSlot(int slot,
                                          const inventory::ItemStack& stack) {
    // Anvil open: slots 0/1 are the inputs (writable), slot 2 is the
    // computed result — take-only like Java's AnvilResultSlot. An
    // empty/reduced write on slot 2 consumes the inputs once
    // (AnvilContainer.onTakeItem).
    {
        std::lock_guard<std::mutex> lock(anvilMutex_);
        if (openAnvilKey_) {
            auto it = anvils_.find(*openAnvilKey_);
            if (it == anvils_.end()) return;
            AnvilData& data = it->second;
            if (slot < 0 || slot > 2) return;
            if (slot == 2) {
                if (data.result.isEmpty()) {
                    if (!stack.isEmpty()) return; // can't place into result
                    return;
                }
                const bool take = stack.isEmpty() ||
                    (stack.item == data.result.item &&
                     stack.count < data.result.count);
                if (!take) return;
                // Java AnvilResultSlot.canTakeStack: taking requires
                // experienceLevel >= levelCost (creative exempt).
                const bool creative = networkHandler_ &&
                    networkHandler_->gameModeId() == 1;
                if (data.levelCost > 0 && !creative) {
                    int playerLevel = 0;
                    {
                        std::lock_guard<std::mutex> playerLock(playerStateMutex_);
                        playerLevel = experienceLevel_;
                    }
                    if (playerLevel < data.levelCost) return;
                }
                const int xpCost = data.levelCost;
                // Java onTakeItem: consume rightConsumed items from the
                // right input (whole stack for same-item repair), clear
                // the left input entirely, reset cost.
                if (data.rightConsumed > 0) {
                    auto& right = data.inputs[1];
                    if (right.count > data.rightConsumed)
                        right.count -= data.rightConsumed;
                    else
                        right = inventory::ItemStack{};
                }
                data.inputs[0] = inventory::ItemStack{};
                data.result = inventory::ItemStack{};
                data.levelCost = 0;
                data.rightConsumed = 0;
                updateAnvilResult(data);
                syncAnvil(*openAnvilKey_);
                // Java onTakeItem -> player.addExperienceLevels(-cost).
                if (xpCost > 0 && !creative) {
                    {
                        std::lock_guard<std::mutex> playerLock(playerStateMutex_);
                        experienceLevel_ = std::max(0, experienceLevel_ - xpCost);
                    }
                    sendExperienceUpdate();
                }
                return;
            }
            data.inputs[static_cast<std::size_t>(slot)] = stack;
            updateAnvilResult(data);
            syncAnvil(*openAnvilKey_);
            return;
        }
    }
    // Furnace open: slots 0-2 are the furnace's input/fuel/output. The
    // client reuses SetChestSlot for them; output (slot 2) only accepts
    // "take" writes — empty, or a strict subset of what's already there —
    // so a modified client can't mint items into the output slot.
    {
        std::lock_guard<std::mutex> lock(furnaceMutex_);
        if (openFurnaceKey_) {
            auto it = furnaces_.find(*openFurnaceKey_);
            if (it == furnaces_.end()) return;
            if (slot < 0 || slot > 2) return;
            auto& target = it->second.items[static_cast<std::size_t>(slot)];
            if (slot == 2 && !target.isEmpty()) {
                const bool take = stack.isEmpty() ||
                    (stack.item == target.item && stack.count <= target.count &&
                     stack.count >= 0);
                if (!take) return;
            } else if (slot == 2) {
                // Output empty: only an empty write is legal.
                if (!stack.isEmpty()) return;
            }
            // Java AbstractFurnaceBlockEntity: taking the output pays out
            // the XP banked while smelting (storedExperience -> orbs).
            if (slot == 2 && !target.isEmpty() &&
                (stack.isEmpty() || stack.count < target.count) &&
                it->second.storedExperience > 0.0f) {
                const float xp = it->second.storedExperience;
                it->second.storedExperience = 0.0f;
                target = stack;
                addExperience(xp);
                return;
            }
            target = stack;
            return;
        }
    }
    std::lock_guard<std::mutex> lock(chestMutex_);
    if (!openChestKey_) return;
    auto it = chests_.find(*openChestKey_);
    if (it == chests_.end()) return;
    it->second.items[static_cast<std::size_t>(slot)] = stack;
}

void IntegratedServer::openFurnace(::world::Dimension dimension, int x, int y,
                                   int z, int type) {
    const int dimInt = static_cast<int>(dimension);
    const auto key = std::make_tuple(dimInt, x, y, z);
    std::array<inventory::ItemStack, 3> snapshot;
    {
        std::lock_guard<std::mutex> lock(furnaceMutex_);
        FurnaceData& data = furnaces_[key];
        data.type = type;
        snapshot = data.items;
        data.syncedItems = data.items;
        data.syncedValid = true;
        data.syncedProps_ = {-1, -1, -1, -1};
        openFurnaceKey_ = key;
    }
    // One container at a time (Java closes the previous screen).
    {
        std::lock_guard<std::mutex> lock(chestMutex_);
        openChestKey_.reset();
    }
    {
        std::lock_guard<std::mutex> lock(anvilMutex_);
        openAnvilKey_.reset();
    }

    auto packet = std::make_shared<OpenChestS2CPacket>();
    packet->blockX = x;
    packet->blockY = y;
    packet->blockZ = z;
    // Private furnace sync id: nonzero routes ContainerSlotUpdate /
    // ContainerPropertyUpdate packets to the open container screen.
    packet->syncId = 1;
    packet->containerSlots = 3;
    packet->containerType = type == 1 ? 9 : type == 2 ? 20 : 13;
    packet->title = type == 1 ? "Blast Furnace" : type == 2 ? "Smoker" : "Furnace";
    packet->items.assign(snapshot.begin(), snapshot.end());
    {
        std::lock_guard<std::mutex> lock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
}

void IntegratedServer::openAnvil(::world::Dimension dimension, int x, int y,
                                 int z) {
    const int dimInt = static_cast<int>(dimension);
    const auto key = std::make_tuple(dimInt, x, y, z);
    std::array<inventory::ItemStack, 3> snapshot;
    {
        std::lock_guard<std::mutex> lock(anvilMutex_);
        AnvilData& data = anvils_[key];
        snapshot[0] = data.inputs[0];
        snapshot[1] = data.inputs[1];
        snapshot[2] = data.result;
        data.synced[0] = data.inputs[0];
        data.synced[1] = data.inputs[1];
        data.synced[2] = data.result;
        data.syncedCost = data.levelCost;
        data.syncedValid = true;
        openAnvilKey_ = key;
    }
    // One container at a time (Java closes the previous screen).
    {
        std::lock_guard<std::mutex> lock(chestMutex_);
        openChestKey_.reset();
    }
    {
        std::lock_guard<std::mutex> lock(furnaceMutex_);
        openFurnaceKey_.reset();
    }

    auto packet = std::make_shared<OpenChestS2CPacket>();
    packet->blockX = x;
    packet->blockY = y;
    packet->blockZ = z;
    packet->syncId = 1;
    packet->containerSlots = 3;
    packet->containerType = 7; // Registry.CONTAINER "anvil"
    packet->title = "Anvil";
    packet->items.assign(snapshot.begin(), snapshot.end());
    {
        std::lock_guard<std::mutex> lock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
}

// Java AnvilContainer.updateResult: material/same-item repair, enchantment
// merging (books and same-item tools), rename, level cost, prior-work and
// "Too Expensive" rules. Prior-work repair cost (AnvilRepairCost NBT) is
// not modeled — every stack counts as fresh.
void IntegratedServer::updateAnvilResult(AnvilData& data) {
    data.result = inventory::ItemStack{};
    data.levelCost = 0;
    data.rightConsumed = 0;

    const auto& left = data.inputs[0];
    const auto& right = data.inputs[1];
    if (left.isEmpty()) return;

    const int maxDamage = inventory::itemMaxDamage(left.item);
    const bool creative = networkHandler_ &&
        networkHandler_->gameModeId() == 1;
    inventory::ItemStack out = left;
    int opCost = 0;   // Java 'i' — repair/enchant/rename operation cost

    // Enchantments live in storedEnchantments on enchanted books and in
    // enchantments everywhere else (Java EnchantmentHelper.getEnchantments).
    auto enchList = [](inventory::ItemStack& s) -> std::vector<enchantment::Slot>& {
        const auto* def = inventory::ItemRegistry::byId(s.item);
        return (def && def->identifier == "minecraft:enchanted_book")
            ? s.storedEnchantments : s.enchantments;
    };
    auto levelOf = [&](const std::vector<enchantment::Slot>& list, int id) {
        for (const auto& e : list) if (e.id == id) return e.level;
        return 0;
    };

    if (!right.isEmpty()) {
        const auto* rightDef = inventory::ItemRegistry::byId(right.item);
        const bool rightBook = rightDef &&
            rightDef->identifier == "minecraft:enchanted_book" &&
            !right.storedEnchantments.empty();
        const auto* leftDef = inventory::ItemRegistry::byId(left.item);
        const bool leftBook = leftDef &&
            leftDef->identifier == "minecraft:enchanted_book";

        if (maxDamage > 0 &&
            inventory::anvilMaterialRepairsItem(left.item, right.item)) {
            // Java canRepair branch: material restores up to maxDamage/4
            // per item; no enchantment merging happens here.
            if (left.damage <= 0) return;
            int damage = left.damage;
            int used = 0;
            while (damage > 0 && used < right.count) {
                const int chunk = std::min(damage, maxDamage / 4);
                if (chunk <= 0) break;
                damage -= chunk;
                ++used;
            }
            if (used == 0) return;
            out.damage = damage;
            opCost += used;
            data.rightConsumed = used;
        } else {
            const bool sameDamageable = right.item == left.item && maxDamage > 0;
            if (!rightBook && !sameDamageable) return; // result stays empty

            // Same-item damage combine (Java: damageable && !book).
            if (maxDamage > 0 && !rightBook) {
                const int remainingLeft = maxDamage - left.damage;
                const int bonus = (maxDamage - right.damage) +
                                  maxDamage * 12 / 100;
                int newDamage = maxDamage - (remainingLeft + bonus);
                if (newDamage < 0) newDamage = 0;
                if (newDamage < left.damage) {
                    out.damage = newDamage;
                    opCost += 2;
                }
            }

            // Java enchantment merge: map2 = right's enchantments
            // (stored for books, regular otherwise).
            const std::vector<enchantment::Slot>& rightEnchants = rightBook
                ? right.storedEnchantments : right.enchantments;
            if (!rightEnchants.empty()) {
                auto& dst = enchList(out);
                bool anyApplied = false;
                bool anyRejected = false;
                for (const auto& incoming : rightEnchants) {
                    if (incoming.id < 0 || incoming.id >= enchantment::COUNT ||
                        incoming.level <= 0) continue;
                    const enchantment::Def& def = enchantment::def(incoming.id);
                    const int q = levelOf(dst, incoming.id);
                    int r = (q == incoming.level)
                        ? incoming.level + 1
                        : std::max(incoming.level, q);
                    // Java bl4: acceptable on the left item, always true
                    // for enchanted_book targets and creative players.
                    bool acceptable = leftBook || creative ||
                        enchantment::isAcceptableItem(incoming.id, left.item);
                    // Same-family enchant already present -> reject the
                    // incoming one (+1 cost per conflict, Java ++i).
                    for (const auto& e : dst) {
                        if (e.id == incoming.id) continue;
                        if (!enchantment::compatible(incoming.id, e.id)) {
                            acceptable = false;
                            ++opCost;
                        }
                    }
                    if (!acceptable) {
                        anyRejected = true;
                        continue;
                    }
                    anyApplied = true;
                    if (r > def.maxLevel) r = def.maxLevel;
                    auto it = std::find_if(dst.begin(), dst.end(),
                        [&](const enchantment::Slot& s) {
                            return s.id == incoming.id; });
                    if (it != dst.end()) it->level = r;
                    else dst.push_back({incoming.id, r});
                    // Java cost: weight table * level, halved for book
                    // right inputs (min 1).
                    int s;
                    switch (def.weight) {
                        case 10: s = 1; break;
                        case 5:  s = 2; break;
                        case 2:  s = 4; break;
                        default: s = 8; break;
                    }
                    if (rightBook) s = std::max(1, s / 2);
                    opCost += s * r;
                    if (left.count > 1) opCost = 40;
                }
                // Java: rejected enchants only -> no result.
                if (anyRejected && !anyApplied) return;
            }
            // Merge path consumes the whole right stack (field_7776 == 0).
            data.rightConsumed = right.count;
        }
    }

    // Java rename: blank field strips a custom name; a different name
    // costs 1. Comparison is against the current display name.
    const bool blank =
        data.rename.find_first_not_of(" \t") == std::string::npos;
    if (blank) {
        if (!left.customName.empty()) {
            out.customName.clear();
            opCost += 1;
        }
    } else {
        std::string display = left.customName;
        if (display.empty()) {
            if (const auto* def = inventory::ItemRegistry::byId(left.item))
                display = def->displayName;
        }
        if (data.rename != display) {
            out.customName = data.rename;
            opCost += 1;
        }
    }

    // Java: no operations -> no result.
    if (opCost <= 0) return;

    data.result = out;
    data.levelCost = opCost;
    // Java: at 40+ levels the result is "Too Expensive!" unless creative.
    if (data.levelCost >= 40 && !creative) {
        data.result = inventory::ItemStack{};
    }
}

// Push changed anvil slots + level-cost property to the open client
// (private sync id 1, same channel as the furnace).
// Caller must hold anvilMutex_.
void IntegratedServer::syncAnvil(
    const std::tuple<int, int, int, int>& key) {
    if (!networkHandler_) return;
    auto it = anvils_.find(key);
    if (it == anvils_.end() || !openAnvilKey_ || *openAnvilKey_ != key)
        return;
    AnvilData& data = it->second;
    const inventory::ItemStack cur[3] = {data.inputs[0], data.inputs[1],
                                         data.result};
    for (int s = 0; s < 3; ++s) {
        const auto& prev = data.synced[s];
        const bool same = cur[s].item == prev.item &&
                          cur[s].count == prev.count &&
                          cur[s].damage == prev.damage &&
                          cur[s].customName == prev.customName;
        if (same) continue;
        data.synced[s] = cur[s];
        auto packet = std::make_shared<
            ::network::packet::s2c::play::ContainerSlotUpdateS2CPacket>();
        packet->syncId = 1;
        packet->slot = s;
        packet->stack = cur[s];
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(packet);
    }
    if (data.syncedCost != data.levelCost) {
        data.syncedCost = data.levelCost;
        auto packet = std::make_shared<
            ::network::packet::s2c::play::ContainerPropertyUpdateS2CPacket>();
        packet->syncId = 1;
        packet->propertyId = 0;
        packet->value = data.levelCost;
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        networkHandler_->sendPacket(packet);
    }
    data.syncedValid = true;
}

void IntegratedServer::handleRenameItem(const std::string& name) {
    std::lock_guard<std::mutex> lock(anvilMutex_);
    if (!openAnvilKey_) return;
    auto it = anvils_.find(*openAnvilKey_);
    if (it == anvils_.end()) return;
    AnvilData& data = it->second;
    if (data.rename == name) return;
    data.rename = name;
    updateAnvilResult(data);
    syncAnvil(*openAnvilKey_);
}

// Java AbstractFurnaceBlockEntity.serverTick: burn fuel, advance cook
// time, consume input / produce output. Runs on the 20 TPS animal-sim
// thread for every furnace in every dimension.
void IntegratedServer::tickFurnaces() {
    std::vector<std::tuple<int, int, int, int>> keys;
    {
        std::lock_guard<std::mutex> lock(furnaceMutex_);
        keys.reserve(furnaces_.size());
        for (const auto& [key, data] : furnaces_) keys.push_back(key);
    }
    static const ::world::RecipeManager::CookType cookTypes[3] = {
        ::world::RecipeManager::CookType::Smelting,
        ::world::RecipeManager::CookType::Blasting,
        ::world::RecipeManager::CookType::Smoking,
    };
    for (const auto& key : keys) {
        std::lock_guard<std::mutex> lock(furnaceMutex_);
        auto it = furnaces_.find(key);
        if (it == furnaces_.end()) continue;
        FurnaceData& data = it->second;
        auto& in = data.items[0];
        auto& fuel = data.items[1];
        auto& out = data.items[2];
        bool slotsChanged[3] = {false, false, false};

        const bool lit = data.litTimeRemaining > 0;
        if (lit) --data.litTimeRemaining;

        ::world::RecipeManager::CookingMatch cook;
        const bool hasInput = !in.isEmpty();
        if (hasInput && data.type >= 0 && data.type <= 2)
            cook = ::world::RecipeManager::matchCooking(in.item, cookTypes[data.type]);
        const bool outputFits = cook.valid &&
            (out.isEmpty() ||
             (out.item == cook.result.item &&
              out.count + cook.result.count <= out.getMaxCount()));
        const bool canSmelt = hasInput && cook.valid && outputFits &&
                              in.count > 0;
        const int fuelTicks = fuel.isEmpty() ? 0 : inventory::fuelBurnTimeTicks(fuel.item);

        if (data.litTimeRemaining > 0 || (canSmelt && fuelTicks > 0)) {
            if (canSmelt && data.litTimeRemaining <= 0 && fuelTicks > 0) {
                // Ignite: one fuel item buys fuelTicks of burn time.
                data.litTotalTime = fuelTicks;
                data.litTimeRemaining = fuelTicks;
                if (fuel.count > 1) --fuel.count;
                else fuel = inventory::ItemStack{};
                slotsChanged[1] = true;
            }
            if (data.litTimeRemaining > 0 && canSmelt) {
                ++data.cookTime;
                data.cookTimeTotal = cook.cookTime > 0 ? cook.cookTime : 200;
                if (data.cookTime >= data.cookTimeTotal) {
                    data.cookTime = 0;
                    if (in.count > 1) --in.count;
                    else in = inventory::ItemStack{};
                    if (out.isEmpty()) out = cook.result;
                    else out.count += cook.result.count;
                    // Java: each smelted item banks its recipe XP.
                    data.storedExperience += cook.experience;
                    slotsChanged[0] = slotsChanged[2] = true;
                }
            } else if (data.litTimeRemaining <= 0 && data.cookTime > 0) {
                data.cookTime = std::max(0, data.cookTime - 2);
            }
        } else if (data.cookTime > 0) {
            data.cookTime = std::max(0, data.cookTime - 2);
        }

        // Push progress + slot diffs to the client while this furnace's
        // GUI is open (private sync id 1).
        const bool isOpen = openFurnaceKey_ && *openFurnaceKey_ == key;
        if (!isOpen || !networkHandler_) continue;
        const int props[4] = {data.litTimeRemaining, data.litTotalTime,
                              data.cookTime, data.cookTimeTotal};
        for (int p = 0; p < 4; ++p) {
            if (data.syncedValid && data.syncedProps_[p] == props[p]) continue;
            data.syncedProps_[p] = props[p];
            auto packet = std::make_shared<
                ::network::packet::s2c::play::ContainerPropertyUpdateS2CPacket>();
            packet->syncId = 1;
            packet->propertyId = p;
            packet->value = props[p];
            {
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                networkHandler_->sendPacket(packet);
            }
        }
        data.syncedValid = true;
        for (int s = 0; s < 3; ++s) {
            const auto& cur = data.items[s];
            const auto& prev = data.syncedItems[s];
            const bool same = cur.item == prev.item && cur.count == prev.count &&
                              cur.damage == prev.damage;
            if (same && !slotsChanged[s]) continue;
            data.syncedItems[s] = cur;
            auto packet = std::make_shared<
                ::network::packet::s2c::play::ContainerSlotUpdateS2CPacket>();
            packet->syncId = 1;
            packet->slot = s;
            packet->stack = cur;
            {
                std::lock_guard<std::mutex> sendLock(networkSendMutex_);
                networkHandler_->sendPacket(packet);
            }
        }
    }
}

void IntegratedServer::handleCloseContainer() {
    {
        std::lock_guard<std::mutex> lock(chestMutex_);
        openChestKey_.reset();
    }
    dropEnchantingContents();
    {
        // Furnace contents stay in the block entity (Java keeps them in
        // the world); only the open-session pointer clears.
        std::lock_guard<std::mutex> lock(furnaceMutex_);
        openFurnaceKey_.reset();
    }
    {
        // Anvil contents are session-only like Java's container.
        std::lock_guard<std::mutex> lock(anvilMutex_);
        openAnvilKey_.reset();
    }

    // Java CraftingTableContainer.close: grid contents drop into the
    // player inventory (overflow spills as item entities).
    std::array<inventory::ItemStack, 9> leftover;
    {
        std::lock_guard<std::mutex> lock(craftingMutex_);
        if (!craftingOpen_) return;
        craftingOpen_ = false;
        leftover = craftingGrid_;
        craftingGrid_.fill(inventory::ItemStack{});
        craftingResult_ = inventory::ItemStack{};
    }

    std::vector<inventory::ItemStack> overflow;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        for (const auto& stack : leftover) {
            if (stack.isEmpty()) continue;
            inventory::ItemStack remaining = stack;
            // Merge into existing partial stacks first.
            for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE && !remaining.isEmpty(); ++i) {
                auto& slot = playerInventory_.main[i];
                if (!slot.isEmpty() && slot.item == remaining.item &&
                    slot.count < slot.getMaxCount()) {
                    const int moved = std::min(slot.getMaxCount() - slot.count,
                                               remaining.count);
                    slot.count += moved;
                    remaining.count -= moved;
                }
            }
            for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE && !remaining.isEmpty(); ++i) {
                auto& slot = playerInventory_.main[i];
                if (!slot.isEmpty()) continue;
                const int moved = std::min(remaining.count, slot.getMaxCount());
                slot = inventory::ItemStack(remaining.item, moved, remaining.damage);
                remaining.count -= moved;
            }
            if (!remaining.isEmpty()) overflow.push_back(remaining);
        }
    }
    sendInventorySync();

    double px = playerX_, py = playerY_, pz = playerZ_;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    for (const auto& stack : overflow)
        dropItemStack(stack.item, stack.count, px, py + 0.5, pz);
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
        itemId = stack.item;
        droppedCount = dropAll ? stack.count : 1;
        stack.count -= droppedCount;
        if (stack.count <= 0) stack = inventory::ItemStack();
        playerInventory_.setSlotByIndex(slot, stack);
    }
    double px = playerX_, py = playerY_, pz = playerZ_;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    dropItemStack(itemId, droppedCount, px, py + 0.5, pz);
    sendInventorySync();
}

void IntegratedServer::handleDropItemStack(const inventory::ItemStack& stack) {
    // Java Container.close / SlotActionType.THROW: the stack becomes an
    // item entity at the player's feet.
    if (stack.isEmpty()) return;
    if (networkHandler_ && networkHandler_->gameModeId() == 3) return;
    double px = playerX_, py = playerY_, pz = playerZ_;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    dropItemStack(stack.item, stack.count, px, py + 0.5, pz);
}

// ---- Enchanting-table container ----------------------------------------

namespace {
bool isLapisStack(const inventory::ItemStack& stack) {
    if (stack.isEmpty()) return false;
    const auto* def = inventory::ItemRegistry::byId(stack.item);
    return def && def->identifier == "minecraft:lapis_lazuli";
}
bool isBookStack(const inventory::ItemStack& stack) {
    if (stack.isEmpty()) return false;
    const auto* def = inventory::ItemRegistry::byId(stack.item);
    return def && def->identifier == "minecraft:book";
}
int enchantedBookItemId() {
    if (const auto* def =
            inventory::ItemRegistry::byIdentifier("minecraft:enchanted_book"))
        return def->id;
    return 0;
}
} // namespace

int IntegratedServer::countBookshelves(int x, int y, int z) {
    // Java EnchantingTableContainer.onContentChanged bookshelf scan: for
    // each of the 8 horizontal neighbors the two cells toward the table
    // must be air, then shelves are probed two blocks out (six probes for
    // diagonal neighbors, two for axial ones).
    world::ServerWorld* world = worldFor(enchantDimension_);
    if (!world) return 0;
    auto isAir = [&](int bx, int by, int bz) {
        return world->getBlock(bx, by, bz) ==
               static_cast<std::uint16_t>(block::BlockId::AIR);
    };
    auto isBookshelf = [&](int bx, int by, int bz) {
        return block::Blocks::fromRawId(world->getBlock(bx, by, bz)).name ==
               "minecraft:bookshelf";
    };
    int count = 0;
    for (int j = -1; j <= 1; ++j) {
        for (int k = -1; k <= 1; ++k) {
            if ((j == 0 && k == 0) || !isAir(x + k, y, z + j) ||
                !isAir(x + k, y + 1, z + j))
                continue;
            if (isBookshelf(x + k * 2, y, z + j * 2)) ++count;
            if (isBookshelf(x + k * 2, y + 1, z + j * 2)) ++count;
            if (k == 0 || j == 0) continue;
            if (isBookshelf(x + k * 2, y, z + j)) ++count;
            if (isBookshelf(x + k * 2, y + 1, z + j)) ++count;
            if (isBookshelf(x + k, y, z + j * 2)) ++count;
            if (isBookshelf(x + k, y + 1, z + j * 2)) ++count;
        }
    }
    return count;
}

void IntegratedServer::updateEnchantingOffers() {
    // Java EnchantingTableContainer.onContentChanged: recompute the three
    // offer powers from the bookshelf count, then pick the displayed
    // enchant for each. The full roll list is regenerated on click with
    // the same seed, so nothing extra needs storing.
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        if (!enchantOpen_) return;
        const bool ok = !enchantItem_.isEmpty() &&
                        enchantment::isEnchantableStack(enchantItem_);
        if (!ok) {
            enchantBookshelves_ = 0;
            for (int j = 0; j < 3; ++j) {
                enchantPower_[j] = 0;
                enchantId_[j] = -1;
                enchantLevel_[j] = -1;
            }
        } else {
            enchantBookshelves_ =
                countBookshelves(enchantX_, enchantY_, enchantZ_);
            std::mt19937 rng(static_cast<std::uint32_t>(enchantSeed_));
            for (int j = 0; j < 3; ++j) {
                enchantPower_[j] = enchantment::calculatePower(
                    rng, j, enchantBookshelves_, enchantItem_);
                enchantId_[j] = -1;
                enchantLevel_[j] = -1;
                if (enchantPower_[j] < j + 1) enchantPower_[j] = 0;
            }
            for (int j = 0; j < 3; ++j) {
                if (enchantPower_[j] <= 0) continue;
                // Java getRandomEnchantments: rng re-seeded per slot.
                std::mt19937 slotRng(
                    static_cast<std::uint32_t>(enchantSeed_ + j));
                auto rolls = enchantment::rollEnchantments(
                    slotRng, enchantItem_, enchantPower_[j], false);
                if (isBookStack(enchantItem_) && rolls.size() > 1) {
                    rolls.erase(rolls.begin() +
                                slotRng() % rolls.size());
                }
                if (rolls.empty()) continue;
                const auto& pick = rolls[slotRng() % rolls.size()];
                enchantId_[j] = pick.enchId;
                enchantLevel_[j] = pick.level;
            }
        }
    }
    sendEnchantingUpdate();
}

void IntegratedServer::sendEnchantingUpdate() {
    if (!networkHandler_) return;
    auto packet = std::make_shared<
        ::network::packet::s2c::play::OpenEnchantingTableS2CPacket>();
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        if (!enchantOpen_) return;
        packet->blockX = enchantX_;
        packet->blockY = enchantY_;
        packet->blockZ = enchantZ_;
        packet->item = enchantItem_;
        packet->lapis = enchantLapis_;
        for (int j = 0; j < 3; ++j) {
            packet->offers[j].power = enchantPower_[j];
            packet->offers[j].enchId = enchantId_[j];
            packet->offers[j].enchLevel = enchantLevel_[j];
        }
    }
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        packet->playerXpLevel = experienceLevel_;
    }
    std::lock_guard<std::mutex> sendLock(networkSendMutex_);
    networkHandler_->sendPacket(packet);
}

void IntegratedServer::openEnchanting(::world::Dimension dimension,
                                      int x, int y, int z) {
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        enchantOpen_ = true;
        enchantDimension_ = dimension;
        enchantX_ = x;
        enchantY_ = y;
        enchantZ_ = z;
        enchantItem_ = inventory::ItemStack{};
        enchantLapis_ = inventory::ItemStack{};
        if (enchantSeed_ == 0) {
            std::mt19937 rng(std::random_device{}());
            enchantSeed_ = static_cast<int>(rng());
        }
    }
    updateEnchantingOffers();
}

void IntegratedServer::handleSetEnchantingSlot(
    int slot, const inventory::ItemStack& stack) {
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        if (!enchantOpen_) return;
        if (slot == 0) {
            // Java Slot.getMaxStackAmount() == 1 for the item slot.
            enchantItem_ = stack;
            if (enchantItem_.count > 1) enchantItem_.count = 1;
        } else if (slot == 1) {
            // Java canInsert: lapis lazuli only.
            if (!stack.isEmpty() && !isLapisStack(stack)) return;
            enchantLapis_ = stack;
        } else {
            return;
        }
    }
    updateEnchantingOffers();
}

void IntegratedServer::handleEnchantItem(int buttonIndex) {
    inventory::ItemStack item;
    inventory::ItemStack lapis;
    int power = 0;
    int lapisNeeded = buttonIndex + 1;
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        if (!enchantOpen_ || buttonIndex < 0 || buttonIndex > 2) return;
        power = enchantPower_[buttonIndex];
        item = enchantItem_;
        lapis = enchantLapis_;
    }
    // Java onButtonClick gates.
    if (power <= 0 || item.isEmpty()) return;
    const bool creative = networkHandler_ &&
                          networkHandler_->gameModeId() == 3;
    int xpLevel = 0;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        xpLevel = experienceLevel_;
    }
    if (!creative) {
        const int lapisCount = isLapisStack(lapis) ? lapis.count : 0;
        if (lapisCount < lapisNeeded) return;
        if (!(xpLevel >= lapisNeeded && xpLevel >= power)) return;
    }

    // Regenerate the offer's full roll list exactly like
    // EnchantingTableContainer.getRandomEnchantments (seed + slot).
    std::vector<enchantment::Roll> rolls;
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        std::mt19937 slotRng(
            static_cast<std::uint32_t>(enchantSeed_ + buttonIndex));
        rolls = enchantment::rollEnchantments(
            slotRng, item, power, false);
        if (isBookStack(item) && rolls.size() > 1) {
            rolls.erase(rolls.begin() + slotRng() % rolls.size());
        }
    }
    if (rolls.empty()) return;

    // Java: books become enchanted_book items carrying
    // StoredEnchantments; everything else gets regular Enchantments.
    inventory::ItemStack result = item;
    const bool book = isBookStack(item);
    if (book) {
        const int bookId = enchantedBookItemId();
        if (bookId <= 0) return;
        result = inventory::ItemStack(bookId, 1, 0);
        for (const auto& roll : rolls)
            enchantment::addStoredEnchantment(result, roll.enchId,
                                              roll.level);
    } else {
        for (const auto& roll : rolls)
            enchantment::addEnchantment(result, roll.enchId, roll.level);
    }

    if (!creative) {
        // Java applyEnchantmentCosts(stack, id+1): deduct button-tier
        // levels and reroll the player's enchantmentTableSeed.
        {
            std::lock_guard<std::mutex> lock(playerStateMutex_);
            experienceLevel_ -= lapisNeeded;
            if (experienceLevel_ < 0) {
                experienceLevel_ = 0;
                experienceProgress_ = 0.0f;
                totalExperience_ = 0;
            }
        }
        {
            std::lock_guard<std::mutex> lock(enchantMutex_);
            enchantLapis_.count -= lapisNeeded;
            if (enchantLapis_.count <= 0) enchantLapis_ = inventory::ItemStack{};
            std::mt19937 rng(std::random_device{}());
            enchantSeed_ = static_cast<int>(rng());
            enchantItem_ = result;
        }
        sendExperienceUpdate();
        sendInventorySync();
    } else {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        enchantItem_ = result;
    }
    // Java onContentChanged after the enchant: seed already rerolled, so
    // the offers refresh for the next click.
    updateEnchantingOffers();
}

void IntegratedServer::handleBookUpdate(const inventory::ItemStack& book,
                                        bool signedBook, int hand,
                                        const std::string& playerName) {
    // Java ServerPlayNetworkHandler.onBookUpdate.
    const auto* writableDef =
        inventory::ItemRegistry::byIdentifier("minecraft:writable_book");
    const auto* writtenDef =
        inventory::ItemRegistry::byIdentifier("minecraft:written_book");
    if (!writableDef || !writtenDef) return;

    inventory::ItemStack result;
    int slotIndex = -1;
    {
        std::lock_guard<std::mutex> lock(inventoryMutex_);
        slotIndex = hand == 0 ? playerInventory_.getSelectedSlot()
                              : inventory::PlayerInventory::OFFHAND_INDEX;
        const inventory::ItemStack held =
            playerInventory_.getSlotByIndex(slotIndex);
        // Java: the sent stack and the held stack must both be writable
        // books or the update is ignored.
        if (book.item != writableDef->id || held.item != writableDef->id)
            return;
        if (!signedBook) {
            // Unsigned: only the "pages" tag is copied onto the held book.
            inventory::ItemStack updated = held;
            updated.bookPages = book.bookPages;
            playerInventory_.setSlotByIndex(slotIndex, updated);
            result = updated;
        } else {
            // Signed: writable_book -> written_book with author, title and
            // pages converted to JSON text components.
            inventory::ItemStack written(writtenDef->id, 1);
            written.bookPages.reserve(book.bookPages.size());
            for (const auto& page : book.bookPages) {
                Texts::LiteralText literal(page);
                written.bookPages.push_back(
                    Texts::Text::Serializer::toJson(literal));
            }
            std::string title = book.bookTitle;
            while (!title.empty() &&
                   (title.back() == ' ' || title.back() == '\t'))
                title.pop_back();
            while (!title.empty() &&
                   (title.front() == ' ' || title.front() == '\t'))
                title.erase(title.begin());
            written.bookTitle = title;
            written.bookAuthor = playerName;
            written.bookGeneration = 0;
            // WrittenBookItem.getName shows the title — surface it through
            // customName so tooltips/GUI labels pick it up.
            written.customName = title;
            playerInventory_.setSlotByIndex(slotIndex, written);
            result = written;
        }
    }
    (void)result;
    sendInventorySync();
}

void IntegratedServer::dropEnchantingContents() {
    // Java EnchantingTableContainer.close -> dropInventory: both slot
    // contents drop as item entities at the player.
    inventory::ItemStack item;
    inventory::ItemStack lapis;
    {
        std::lock_guard<std::mutex> lock(enchantMutex_);
        if (!enchantOpen_) return;
        enchantOpen_ = false;
        item = enchantItem_;
        lapis = enchantLapis_;
        enchantItem_ = inventory::ItemStack{};
        enchantLapis_ = inventory::ItemStack{};
    }
    double px = playerX_, py = playerY_, pz = playerZ_;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
    }
    for (const auto& stack : {item, lapis}) {
        if (stack.isEmpty()) continue;
        // Merge into the inventory first (Java drops entities only for
        // what doesn't fit — dropInventory uses addStack which merges).
        bool fullyPlaced = false;
        {
            std::lock_guard<std::mutex> lock(inventoryMutex_);
            inventory::ItemStack remaining = stack;
            for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE &&
                            !remaining.isEmpty(); ++i) {
                auto& slot = playerInventory_.main[i];
                if (!slot.isEmpty() && slot.item == remaining.item &&
                    slot.count < slot.getMaxCount()) {
                    const int moved = std::min(
                        slot.getMaxCount() - slot.count, remaining.count);
                    slot.count += moved;
                    remaining.count -= moved;
                }
            }
            for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE &&
                            !remaining.isEmpty(); ++i) {
                auto& slot = playerInventory_.main[i];
                if (!slot.isEmpty()) continue;
                const int moved =
                    std::min(remaining.count, slot.getMaxCount());
                slot = inventory::ItemStack(remaining.item, moved,
                                            remaining.damage);
                slot.customName = remaining.customName;
                slot.enchantments = remaining.enchantments;
                slot.storedEnchantments = remaining.storedEnchantments;
                remaining.count -= moved;
            }
            fullyPlaced = remaining.isEmpty();
            if (!fullyPlaced)
                dropItemStack(remaining.item, remaining.count,
                              px, py + 0.5, pz);
        }
        (void)fullyPlaced;
    }
    sendInventorySync();
}

// ---- Crafting-table container ------------------------------------------

void IntegratedServer::openCrafting(int x, int y, int z) {
    inventory::ItemStack result;
    {
        std::lock_guard<std::mutex> lock(craftingMutex_);
        craftingOpen_ = true;
        craftingX_ = x; craftingY_ = y; craftingZ_ = z;
        craftingGrid_.fill(inventory::ItemStack{});
        craftingResult_ = ::world::RecipeManager::matchCrafting(craftingGrid_).result;
        result = craftingResult_;
    }

    auto packet = std::make_shared<OpenCraftingTableS2CPacket>();
    packet->blockX = x;
    packet->blockY = y;
    packet->blockZ = z;
    {
        std::lock_guard<std::mutex> lock(craftingMutex_);
        packet->grid = craftingGrid_;
    }
    packet->result = result;
    {
        std::lock_guard<std::mutex> lock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
}

void IntegratedServer::handleSetCraftingSlot(int slot,
                                             const inventory::ItemStack& stack) {
    inventory::ItemStack result;
    inventory::ItemStack previous;
    {
        std::lock_guard<std::mutex> lock(craftingMutex_);
        // Slots 9-12 are the player inventory's 2x2 crafting grid — always
        // live (no open-screen gate, like Java's PlayerContainer).
        if (slot >= 9 && slot <= 12) {
            playerCraftGrid_[static_cast<std::size_t>(slot - 9)] = stack;
            const ::world::CraftingMatch match =
                ::world::RecipeManager::matchCrafting2x2(playerCraftGrid_);
            previous = playerCraftResult_;
            playerCraftResult_ = match.result;
            result = playerCraftResult_;
        } else {
            if (!craftingOpen_ || slot < 0 || slot >= 9) return;
            craftingGrid_[static_cast<std::size_t>(slot)] = stack;
            const ::world::CraftingMatch match =
                ::world::RecipeManager::matchCrafting(craftingGrid_);
            previous = craftingResult_;
            craftingResult_ = match.result;
            result = craftingResult_;
        }
    }

    // Slot spam (e.g. holding right-click) rewrites the same grid states —
    // only push a result update when it actually changed.
    if (result.item == previous.item && result.count == previous.count &&
        result.damage == previous.damage)
        return;

    auto packet = std::make_shared<CraftingResultS2CPacket>();
    packet->result = result;
    {
        std::lock_guard<std::mutex> lock(networkSendMutex_);
        if (networkHandler_) networkHandler_->sendPacket(packet);
    }
}

void IntegratedServer::handleCraftResult(const inventory::ItemStack& carried) {
    inventory::ItemStack result;
    inventory::ItemStack crafted;
    {
        std::lock_guard<std::mutex> lock(craftingMutex_);
        if (!craftingOpen_) return;
        const ::world::CraftingMatch match =
            ::world::RecipeManager::matchCrafting(craftingGrid_);
        if (!match.valid) {
            result = craftingResult_;
        } else {
            // The item this craft produced — captured before craftingResult_
            // is recomputed from the remaining grid (which may be empty or
            // yield a different recipe).
            crafted = match.result;
            // Consume one item from each grid slot the recipe uses, then
            // recompute the result for the remaining ingredients.
            for (int i = 0; i < 9; ++i) {
                if (!match.consume[i]) continue;
                auto& grid = craftingGrid_[i];
                if (grid.count > 1) --grid.count;
                else grid = inventory::ItemStack{};
            }
            craftingResult_ = ::world::RecipeManager::matchCrafting(craftingGrid_).result;
            result = craftingResult_;
        }
    }

    // The carried stack is client-predicted; only sanity-check it lines up
    // with the item that was just crafted before echoing it back. The
    // cursor may already hold the same item (merge), so the carried item's
    // id must equal the crafted item's id — NOT the recomputed result,
    // which is empty once the recipe is fully consumed.
    inventory::ItemStack echoed = carried;
    if (!carried.isEmpty() && !crafted.isEmpty() &&
        carried.item != crafted.item) {
        echoed = inventory::ItemStack{};
    }
    if (echoed.count > echoed.getMaxCount()) echoed.count = echoed.getMaxCount();

    {
        std::lock_guard<std::mutex> sendLock(networkSendMutex_);
        if (networkHandler_) {
            auto resultPacket = std::make_shared<CraftingResultS2CPacket>();
            resultPacket->result = result;
            networkHandler_->sendPacket(resultPacket);
            auto cursorPacket = std::make_shared<CraftingCursorS2CPacket>();
            cursorPacket->carried = echoed;
            networkHandler_->sendPacket(cursorPacket);
        }
    }
}

void IntegratedServer::savePersistedChests() {
    std::shared_ptr<::world::WorldSaveHandler> handler;
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        handler = saveHandler_;
    }
    if (!handler) return;
    for (const auto dimension : {
            ::world::Dimension::Overworld, ::world::Dimension::Nether,
            ::world::Dimension::End}) {
        std::vector<::world::SavedChest> chests;
        {
            std::lock_guard<std::mutex> lock(chestMutex_);
            for (const auto& [key, data] : chests_) {
                if (std::get<0>(key) != static_cast<int>(dimension)) continue;
                ::world::SavedChest saved;
                saved.x = std::get<1>(key);
                saved.y = std::get<2>(key);
                saved.z = std::get<3>(key);
                saved.lootTable = data.lootTable;
                saved.lootRolled = data.lootRolled;
                for (std::size_t i = 0; i < data.items.size(); ++i) {
                    const auto& s = data.items[i];
                    if (s.isEmpty()) continue;
                    ::world::SavedChestItem savedItem;
                    savedItem.slot = static_cast<int>(i);
                    savedItem.item = s.item;
                    savedItem.count = s.count;
                    savedItem.damage = s.damage;
                    savedItem.customName = s.customName;
                    savedItem.enchants = enchantment::encodeEnchants(s);
                    savedItem.bookPages =
                        inventory::encodeBookPages(s.bookPages);
                    savedItem.bookTitle = s.bookTitle;
                    savedItem.bookAuthor = s.bookAuthor;
                    savedItem.bookGeneration = s.bookGeneration;
                    saved.items.push_back(std::move(savedItem));
                }
                chests.push_back(std::move(saved));
            }
        }
        handler->saveChests(dimension, chests);
    }
}

void IntegratedServer::loadPersistedChests() {
    std::shared_ptr<::world::WorldSaveHandler> handler;
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        handler = saveHandler_;
    }
    if (!handler) return;
    for (const auto dimension : {
            ::world::Dimension::Overworld, ::world::Dimension::Nether,
            ::world::Dimension::End}) {
        for (const ::world::SavedChest& saved : handler->loadChests(dimension)) {
            auto& data = chests_[std::make_tuple(
                static_cast<int>(dimension), saved.x, saved.y, saved.z)];
            data.lootTable = saved.lootTable;
            data.lootRolled = saved.lootRolled;
            data.items.fill(inventory::ItemStack{});
            for (const auto& item : saved.items) {
                if (item.slot < 0 || item.slot >= 27) continue;
                inventory::ItemStack stack(item.item, item.count, item.damage);
                stack.customName = item.customName;
                enchantment::decodeEnchants(stack, item.enchants);
                stack.bookPages = inventory::decodeBookPages(item.bookPages);
                stack.bookTitle = item.bookTitle;
                stack.bookAuthor = item.bookAuthor;
                stack.bookGeneration = item.bookGeneration;
                data.items[static_cast<std::size_t>(item.slot)] = stack;
            }
        }
    }
}

void IntegratedServer::savePersistedFurnaces() {
    std::shared_ptr<::world::WorldSaveHandler> handler;
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        handler = saveHandler_;
    }
    if (!handler) return;
    for (const auto dimension : {
            ::world::Dimension::Overworld, ::world::Dimension::Nether,
            ::world::Dimension::End}) {
        std::vector<::world::SavedFurnace> furnaces;
        {
            std::lock_guard<std::mutex> lock(furnaceMutex_);
            for (const auto& [key, data] : furnaces_) {
                if (std::get<0>(key) != static_cast<int>(dimension)) continue;
                ::world::SavedFurnace saved;
                saved.x = std::get<1>(key);
                saved.y = std::get<2>(key);
                saved.z = std::get<3>(key);
                saved.type = data.type;
                saved.litTimeRemaining = data.litTimeRemaining;
                saved.litTotalTime = data.litTotalTime;
                saved.cookTime = data.cookTime;
                saved.cookTimeTotal = data.cookTimeTotal;
                for (std::size_t i = 0; i < data.items.size(); ++i) {
                    const auto& s = data.items[i];
                    if (s.isEmpty()) continue;
                    ::world::SavedChestItem savedItem;
                    savedItem.slot = static_cast<int>(i);
                    savedItem.item = s.item;
                    savedItem.count = s.count;
                    savedItem.damage = s.damage;
                    savedItem.customName = s.customName;
                    savedItem.enchants = enchantment::encodeEnchants(s);
                    savedItem.bookPages =
                        inventory::encodeBookPages(s.bookPages);
                    savedItem.bookTitle = s.bookTitle;
                    savedItem.bookAuthor = s.bookAuthor;
                    savedItem.bookGeneration = s.bookGeneration;
                    saved.items.push_back(std::move(savedItem));
                }
                furnaces.push_back(std::move(saved));
            }
        }
        handler->saveFurnaces(dimension, furnaces);
    }
}

void IntegratedServer::loadPersistedFurnaces() {
    std::shared_ptr<::world::WorldSaveHandler> handler;
    {
        std::lock_guard<std::mutex> lock(autosaveMutex_);
        handler = saveHandler_;
    }
    if (!handler) return;
    for (const auto dimension : {
            ::world::Dimension::Overworld, ::world::Dimension::Nether,
            ::world::Dimension::End}) {
        for (const ::world::SavedFurnace& saved : handler->loadFurnaces(dimension)) {
            std::lock_guard<std::mutex> lock(furnaceMutex_);
            auto& data = furnaces_[std::make_tuple(
                static_cast<int>(dimension), saved.x, saved.y, saved.z)];
            data.type = saved.type;
            data.litTimeRemaining = saved.litTimeRemaining;
            data.litTotalTime = saved.litTotalTime;
            data.cookTime = saved.cookTime;
            data.cookTimeTotal = saved.cookTimeTotal > 0 ? saved.cookTimeTotal : 200;
            data.items.fill(inventory::ItemStack{});
            for (const auto& item : saved.items) {
                if (item.slot < 0 || item.slot >= 3) continue;
                inventory::ItemStack stack(item.item, item.count, item.damage);
                stack.customName = item.customName;
                enchantment::decodeEnchants(stack, item.enchants);
                stack.bookPages = inventory::decodeBookPages(item.bookPages);
                stack.bookTitle = item.bookTitle;
                stack.bookAuthor = item.bookAuthor;
                stack.bookGeneration = item.bookGeneration;
                data.items[static_cast<std::size_t>(item.slot)] = stack;
            }
        }
    }
}

// ---- Pressure plates ---------------------------------------------------

void IntegratedServer::tickPressurePlates() {
    static int counter = 0;
    if (++counter % 10 != 0) return;

    double px = 0.0, py = 0.0, pz = 0.0;
    ::world::Dimension dimension = ::world::Dimension::Overworld;
    {
        std::lock_guard<std::mutex> lock(playerStateMutex_);
        px = playerX_; py = playerY_; pz = playerZ_;
        dimension = playerDimension_;
    }
    world::ServerWorld* world = worldFor(dimension);
    if (!world) return;

    // Entities standing near the player that can press plates.
    struct StandingEntity { double x, y, z; };
    std::vector<StandingEntity> entities;
    entities.push_back({px, py, pz});
    {
        std::lock_guard<std::mutex> lock(animalsMutex_);
        for (const auto& [id, animal] : animals_) {
            if (!animal || animal->isDead() ||
                animal->getDimension() != dimension) continue;
            const double dx = animal->getX() - px;
            const double dz = animal->getZ() - pz;
            if (dx * dx + dz * dz > 144.0) continue;
            entities.push_back({animal->getX(), animal->getY(), animal->getZ()});
        }
    }

    const auto endsWith = [](const std::string& name, const char* suffix) {
        const std::size_t n = std::strlen(suffix);
        return name.size() >= n && name.compare(name.size() - n, n, suffix) == 0;
    };
    const int centerX = static_cast<int>(std::floor(px));
    const int centerY = static_cast<int>(std::floor(py));
    const int centerZ = static_cast<int>(std::floor(pz));

    for (int dy = -3; dy <= 3; ++dy)
        for (int dz = -8; dz <= 8; ++dz)
            for (int dx = -8; dx <= 8; ++dx) {
                const int bx = centerX + dx, by = centerY + dy,
                          bz = centerZ + dz;
                const std::uint16_t raw = world->getBlock(bx, by, bz);
                if (raw == 0) continue;
                const auto& def = block::Blocks::fromRawId(raw);
                if (!endsWith(def.name, "_pressure_plate")) continue;

                const std::string key = block::Blocks::stateKeyOf(
                    static_cast<block::BlockId>(raw));
                const bool powered = key.find("powered=true") != std::string::npos;
                bool occupied = false;
                for (const auto& e : entities) {
                    // Plate sensitivity box: the block's footprint shrunk
                    // slightly, ~0.25 tall (Java's plate AABB).
                    if (std::abs(e.x - (bx + 0.5)) > 0.75 ||
                        std::abs(e.z - (bz + 0.5)) > 0.75) continue;
                    if (e.y < static_cast<double>(by) - 0.2 ||
                        e.y > static_cast<double>(by) + 0.75) continue;
                    occupied = true;
                    break;
                }
                if (occupied == powered) continue;

                std::unordered_map<std::string, std::string> props;
                std::size_t start = 0;
                while (start <= key.size()) {
                    const std::size_t sep = key.find(';', start);
                    const std::string kv = key.substr(
                        start, sep == std::string::npos ? std::string::npos
                                                        : sep - start);
                    const std::size_t eq = kv.find('=');
                    if (eq != std::string::npos)
                        props[kv.substr(0, eq)] = kv.substr(eq + 1);
                    if (sep == std::string::npos) break;
                    start = sep + 1;
                }
                props["powered"] = occupied ? "true" : "false";
                const std::uint16_t next = static_cast<std::uint16_t>(
                    block::Blocks::stateId(def.name, props));
                if (!world->setBlock(bx, by, bz, next)) continue;
                sendBlockUpdate(bx, by, bz, next, dimension);

                // Java: a powered plate opens adjacent doors/trapdoors/
                // fence gates; stepping off closes them again.
                static const int kDirs[4][2] = {{1,0},{-1,0},{0,1},{0,-1}};
                for (const auto& d : kDirs) {
                    const int nx = bx + d[0], ny = by, nz = bz + d[1];
                    const std::uint16_t nraw = world->getBlock(nx, ny, nz);
                    if (nraw == 0) continue;
                    const auto& ndef = block::Blocks::fromRawId(nraw);
                    const std::string& nn = ndef.name;
                    const bool doorLike =
                        (nn.size() >= 5 && nn.compare(nn.size()-5,5,"_door")==0) ||
                        (nn.size() >= 9 && nn.compare(nn.size()-9,9,"_trapdoor")==0) ||
                        (nn.size() >= 11 && nn.compare(nn.size()-11,11,"_fence_gate")==0);
                    if (!doorLike) continue;
                    const std::string nkey = block::Blocks::stateKeyOf(
                        static_cast<block::BlockId>(nraw));
                    if (nkey.find("open=") == std::string::npos) continue;
                    std::unordered_map<std::string, std::string> nprops;
                    std::size_t ns = 0;
                    while (ns <= nkey.size()) {
                        const std::size_t sep = nkey.find(';', ns);
                        const std::string kv = nkey.substr(
                            ns, sep == std::string::npos ? std::string::npos
                                                         : sep - ns);
                        const std::size_t eq = kv.find('=');
                        if (eq != std::string::npos)
                            nprops[kv.substr(0, eq)] = kv.substr(eq + 1);
                        if (sep == std::string::npos) break;
                        ns = sep + 1;
                    }
                    nprops["open"] = occupied ? "true" : "false";
                    nprops["powered"] = occupied ? "true" : "false";
                    const std::uint16_t nnext = static_cast<std::uint16_t>(
                        block::Blocks::stateId(nn, nprops));
                    if (!world->setBlock(nx, ny, nz, nnext)) continue;
                    sendBlockUpdate(nx, ny, nz, nnext, dimension);
                    // Doors: flip the other half to match.
                    if (nn.size() >= 5 &&
                        nn.compare(nn.size() - 5, 5, "_door") == 0) {
                        const int otherY =
                            ny + (nkey.find("half=upper") != std::string::npos
                                      ? -1 : 1);
                        const std::uint16_t otherRaw =
                            world->getBlock(nx, otherY, nz);
                        if (block::Blocks::fromRawId(otherRaw).name == nn) {
                            const std::string okey = block::Blocks::stateKeyOf(
                                static_cast<block::BlockId>(otherRaw));
                            std::unordered_map<std::string, std::string> oprops;
                            std::size_t os = 0;
                            while (os <= okey.size()) {
                                const std::size_t sep = okey.find(';', os);
                                const std::string kv = okey.substr(
                                    os, sep == std::string::npos
                                              ? std::string::npos : sep - os);
                                const std::size_t eq = kv.find('=');
                                if (eq != std::string::npos)
                                    oprops[kv.substr(0, eq)] = kv.substr(eq + 1);
                                if (sep == std::string::npos) break;
                                os = sep + 1;
                            }
                            oprops["open"] = occupied ? "true" : "false";
                            oprops["powered"] = occupied ? "true" : "false";
                            const std::uint16_t onext =
                                static_cast<std::uint16_t>(
                                    block::Blocks::stateId(nn, oprops));
                            if (world->setBlock(nx, otherY, nz, onext))
                                sendBlockUpdate(nx, otherY, nz, onext, dimension);
                        }
                    }
                }
            }
}

} // namespace server
