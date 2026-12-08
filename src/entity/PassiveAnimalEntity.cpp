#include "entity/PassiveAnimalEntity.h"

#include "block/Blocks.h"
#include "entity/EntityType.h"
#include "entity/ai/goal/BlazeGoal.h"
#include "entity/ai/goal/EndermanGoal.h"
#include "entity/ai/goal/DoorInteractGoal.h"
#include "entity/ai/goal/AcquireJobSiteGoal.h"
#include "entity/ai/goal/GolemGoal.h"
#include "entity/ai/goal/EatGrassGoal.h"
#include "entity/ai/goal/EscapeDangerGoal.h"
#include "entity/ai/goal/HostileMeleeGoal.h"
#include "entity/ai/goal/HostileRangedGoal.h"
#include "entity/ai/goal/CreeperFuseGoal.h"
#include "entity/ai/goal/SlimeHopGoal.h"
#include "entity/ai/goal/WitchPotionGoal.h"
#include "entity/ai/goal/MobLeapGoal.h"
#include "entity/ai/goal/PhantomSwoopGoal.h"
#include "entity/ai/goal/LookAroundGoal.h"
#include "entity/ai/goal/LookAtEntityGoal.h"
#include "entity/ai/goal/WanderAroundFarGoal.h"
#include "world/structure/StructureFeature.h"
#include "world/gen/BiomeRegistry.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <unordered_set>

namespace entity {

std::vector<PassiveAnimalSpawn> generatePassiveAnimalSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks) {
    constexpr std::size_t expectedSize = 16u * 16u * 256u;
    if (chunkBlocks.size() != expectedSize) return {};

    std::uint32_t seed = static_cast<std::uint32_t>(worldSeed) ^
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(worldSeed) >> 32) ^
        static_cast<std::uint32_t>(chunkX * 0x9e3779b9u) ^
        static_cast<std::uint32_t>(chunkZ * 0x85ebca6bu);
    std::mt19937 random(seed);
    std::vector<std::array<int, 3>> grassColumns;
    for (int z = 1; z < 15; ++z) {
        for (int x = 1; x < 15; ++x) {
            for (int y = 254; y >= 1; --y) {
                const std::uint16_t block = chunkBlocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                if (block == static_cast<std::uint16_t>(block::BlockId::AIR) ||
                    block == static_cast<std::uint16_t>(block::BlockId::WATER)) continue;
                if (block == static_cast<std::uint16_t>(block::BlockId::GRASS_BLOCK)) {
                    grassColumns.push_back({x, z, y + 1});
                }
                break;
            }
        }
    }
    if (grassColumns.empty()) return {};
    std::shuffle(grassColumns.begin(), grassColumns.end(), random);

    // Spawn pool comes from the entity-type registry's OverworldPassive
    // group, so newly registered passive types spawn automatically.
    const auto spawnableIds = EntityTypes::typeIdsInSpawnGroup(
        EntityTypeDefinition::SpawnGroup::OverworldPassive);

    std::vector<PassiveAnimalSpawn> spawns;
    const std::size_t count = std::min<std::size_t>(2, grassColumns.size());
    spawns.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        const int localX = grassColumns[index][0];
        const int localZ = grassColumns[index][1];
        const int localY = grassColumns[index][2];
        const int worldX = chunkX * 16 + localX;
        const int worldZ = chunkZ * 16 + localZ;
        std::uint32_t idHash = seed ^ static_cast<std::uint32_t>(worldX * 0x45d9f3b) ^
                               static_cast<std::uint32_t>(worldZ * 0x119de1f3);
        idHash ^= idHash >> 16;
        idHash *= 0x7feb352d;
        idHash ^= idHash >> 15;
        const std::int32_t entityId = 1000000000 + static_cast<std::int32_t>(idHash & 0x3fffffff);
        const int typeId = spawnableIds.empty()
            ? static_cast<int>(PassiveAnimalKind::COW)
            : spawnableIds[random() % spawnableIds.size()];
        spawns.push_back({entityId, typeId, worldX + 0.5, static_cast<double>(localY), worldZ + 0.5});
    }
    return spawns;
}

std::vector<PassiveAnimalSpawn> generateNetherMobSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks) {
    constexpr std::size_t expectedSize = 16u * 16u * 256u;
    if (chunkBlocks.size() != expectedSize) return {};

    std::uint32_t seed = static_cast<std::uint32_t>(worldSeed) ^
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(worldSeed) >> 32) ^
        static_cast<std::uint32_t>(chunkX * 0x9e3779b9u) ^
        static_cast<std::uint32_t>(chunkZ * 0x85ebca6bu);
    std::mt19937 random(seed);

    // Java NetherBiome MONSTER entries weighted zombie pigman 100 / ghast
    // 50 — pick proportionally from the registry's NetherMonster group.
    const auto pigmanId = EntityTypes::registry().getId("minecraft:zombie_pigman");
    const auto ghastId = EntityTypes::registry().getId("minecraft:ghast");
    if (pigmanId < 0 || ghastId < 0) return {};

    // Find netherrack surface columns: the topmost solid block must be
    // netherrack (Java pigman spawn rule), with air above it.
    std::vector<std::array<int, 3>> surfaceColumns;
    const std::uint16_t air = static_cast<std::uint16_t>(block::BlockId::AIR);
    for (int z = 1; z < 15; ++z) {
        for (int x = 1; x < 15; ++x) {
            for (int y = 127; y >= 1; --y) {
                const std::uint16_t block =
                    chunkBlocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                if (block == air) continue;
                const std::string& name = block::Blocks::fromRawId(block).name;
                if (name == "minecraft:lava") continue;
                // Need two air blocks above: pigmen are 1.95 tall.
                if (name == "minecraft:netherrack" && y + 2 <= 127 &&
                    chunkBlocks[(static_cast<std::size_t>(y + 1) * 16 + z) * 16 + x] == air &&
                    chunkBlocks[(static_cast<std::size_t>(y + 2) * 16 + z) * 16 + x] == air) {
                    surfaceColumns.push_back({x, z, y});
                }
                break; // only the topmost solid matters
            }
        }
    }
    if (surfaceColumns.empty()) return {};
    std::shuffle(surfaceColumns.begin(), surfaceColumns.end(), random);

    std::vector<PassiveAnimalSpawn> spawns;
    const std::size_t count = std::min<std::size_t>(2, surfaceColumns.size());
    spawns.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        const int localX = surfaceColumns[index][0];
        const int localZ = surfaceColumns[index][1];
        const int surfaceY = surfaceColumns[index][2];
        const int worldX = chunkX * 16 + localX;
        const int worldZ = chunkZ * 16 + localZ;
        std::uint32_t idHash = seed ^ static_cast<std::uint32_t>(worldX * 0x45d9f3b) ^
                               static_cast<std::uint32_t>(worldZ * 0x119de1f3);
        idHash ^= idHash >> 16;
        idHash *= 0x7feb352d;
        idHash ^= idHash >> 15;
        const std::int32_t entityId = 1000000000 + static_cast<std::int32_t>(idHash & 0x3fffffff);
        // Java weights: pigman 100, ghast 50.
        const bool ghast = (random() % 3) == 0;
        const int typeId = ghast ? ghastId : pigmanId;
        // Ghasts hover above the terrain like Java's flying mobs; pigmen
        // stand on the surface. Cap below the bedrock roof (y>=128).
        const double spawnY = ghast
            ? std::min(static_cast<double>(surfaceY) + 1.0 + (random() % 8), 120.0)
            : static_cast<double>(surfaceY) + 1.0;
        spawns.push_back({entityId, typeId, worldX + 0.5, spawnY, worldZ + 0.5});
    }
    return spawns;
}

// Java's slime-chunk hash (ChunkGenerator.isSlimeChunk approximation).
static bool isSlimeChunk(std::int64_t seed, int chunkX, int chunkZ) {
    long long i = static_cast<long long>(
        chunkX * chunkX * 4987142LL) ^ static_cast<long long>(
        chunkZ * chunkZ * 5947611LL) ^ seed;
    i = i * i * 13621LL ^ i * 12820163LL;
    return ((i >> 24) % 10) == 0;
}

static bool biomeNameHas(const std::vector<std::uint8_t>& biomes,
                         const char* needle) {
    for (std::uint8_t raw : biomes) {
        const std::string& name =
            ::world::gen::BiomeRegistry::fromRawId(raw).name;
        if (name.find(needle) != std::string::npos) return true;
    }
    return false;
}

std::vector<PassiveAnimalSpawn> generateOverworldMobSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks,
    const std::vector<std::uint8_t>& chunkBiomes) {
    constexpr std::size_t expectedSize = 16u * 16u * 256u;
    if (chunkBlocks.size() != expectedSize) return {};

    std::uint32_t seed = static_cast<std::uint32_t>(worldSeed) ^
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(worldSeed) >> 32) ^
        static_cast<std::uint32_t>(chunkX * 0x9e3779b9u) ^
        static_cast<std::uint32_t>(chunkZ * 0x85ebca6bu);
    std::mt19937 random(seed);

    const auto idOf = [](const char* name) {
        return EntityTypes::registry().getId(name);
    };
    const int zombieId = idOf("minecraft:zombie");
    const int huskId = idOf("minecraft:husk");
    const int skeletonId = idOf("minecraft:skeleton");
    const int strayId = idOf("minecraft:stray");
    const int creeperId = idOf("minecraft:creeper");
    const int spiderId = idOf("minecraft:spider");
    const int witchId = idOf("minecraft:witch");
    const int slimeId = idOf("minecraft:slime");
    const int phantomId = idOf("minecraft:phantom");
    const int drownedId = idOf("minecraft:drowned");
    if (zombieId < 0 || skeletonId < 0 || creeperId < 0 ||
        spiderId < 0) return {};

    // Weighted spawn table — approximates Java's OverworldBiome MONSTER
    // entries. Husk is desert-only, stray ice/snow-only, witch swamp-only;
    // biome-restricted entries are filtered below.
    struct Entry { int typeId; int weight; };
    std::vector<Entry> table = {
        {zombieId, 24}, {skeletonId, 20}, {creeperId, 20},
        {spiderId, 15}, {phantomId, 3},
    };
    const bool swamp = biomeNameHas(chunkBiomes, "swamp");
    const bool desert = biomeNameHas(chunkBiomes, "desert");
    const bool frozen = biomeNameHas(chunkBiomes, "ice") ||
                        biomeNameHas(chunkBiomes, "snow");
    const bool waterBiome = biomeNameHas(chunkBiomes, "ocean") ||
                            biomeNameHas(chunkBiomes, "river");
    if (huskId >= 0 && desert) table.push_back({huskId, 12});
    if (strayId >= 0 && frozen) table.push_back({strayId, 12});
    if (witchId >= 0 && swamp) table.push_back({witchId, 5});
    if (slimeId >= 0 && (swamp || isSlimeChunk(worldSeed, chunkX, chunkZ)))
        table.push_back({slimeId, swamp ? 8 : 12});
    int totalWeight = 0;
    for (const auto& e : table) totalWeight += e.weight;
    if (totalWeight <= 0) return {};

    // Surface columns: topmost solid block with two air blocks above
    // (covers zombies/skeletons/etc up to ~2 blocks tall).
    std::vector<std::array<int, 3>> surfaceColumns;
    std::vector<std::array<int, 3>> waterColumns;
    const std::uint16_t air = static_cast<std::uint16_t>(block::BlockId::AIR);
    const std::uint16_t water =
        static_cast<std::uint16_t>(block::BlockId::WATER);
    for (int z = 1; z < 15; ++z) {
        for (int x = 1; x < 15; ++x) {
            for (int y = 127; y >= 1; --y) {
                const std::uint16_t block =
                    chunkBlocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                if (block == air) continue;
                if (block == water) {
                    // Water surface: two air blocks above the topmost
                    // water block -> drowned spawn column (Java spawns
                    // drowned throughout the water column; we take the
                    // surface for simplicity).
                    if (waterBiome && y + 2 <= 127 &&
                        chunkBlocks[(static_cast<std::size_t>(y + 1) * 16 + z) * 16 + x] == air &&
                        chunkBlocks[(static_cast<std::size_t>(y + 2) * 16 + z) * 16 + x] == air) {
                        waterColumns.push_back({x, z, y});
                    }
                    break;
                }
                const std::string& name = block::Blocks::fromRawId(block).name;
                if (name == "minecraft:lava" || name == "minecraft:leaves" ||
                    name == "minecraft:leaves2") break;
                if (y + 2 <= 127 &&
                    chunkBlocks[(static_cast<std::size_t>(y + 1) * 16 + z) * 16 + x] == air &&
                    chunkBlocks[(static_cast<std::size_t>(y + 2) * 16 + z) * 16 + x] == air) {
                    surfaceColumns.push_back({x, z, y});
                }
                break; // only the topmost solid matters
            }
        }
    }
    if (surfaceColumns.empty() && waterColumns.empty()) return {};
    std::shuffle(surfaceColumns.begin(), surfaceColumns.end(), random);
    std::shuffle(waterColumns.begin(), waterColumns.end(), random);

    auto nextId = [&](int wx, int wz) {
        std::uint32_t idHash = seed ^ static_cast<std::uint32_t>(wx * 0x45d9f3b) ^
                               static_cast<std::uint32_t>(wz * 0x119de1f3);
        idHash ^= idHash >> 16;
        idHash *= 0x7feb352d;
        idHash ^= idHash >> 15;
        return 1000000000 + static_cast<std::int32_t>(idHash & 0x3fffffff);
    };
    auto pickType = [&]() {
        int roll = static_cast<int>(random() % static_cast<std::uint32_t>(totalWeight));
        for (const auto& e : table) {
            roll -= e.weight;
            if (roll < 0) return e.typeId;
        }
        return table.front().typeId;
    };

    std::vector<PassiveAnimalSpawn> spawns;
    // 1-3 hostiles per chunk — Java's per-area caps are approximated;
    // despawn rules keep the population bounded anyway.
    const std::size_t count =
        std::min<std::size_t>(surfaceColumns.size(),
                              1 + static_cast<std::size_t>(random() % 3));
    for (std::size_t index = 0; index < count; ++index) {
        const auto& col = surfaceColumns[index];
        const int wx = chunkX * 16 + col[0];
        const int wz = chunkZ * 16 + col[1];
        PassiveAnimalSpawn spawn;
        spawn.entityId = nextId(wx, wz);
        spawn.typeId = pickType();
        spawn.x = wx + 0.5;
        spawn.y = static_cast<double>(col[2]) + 1.0;
        spawn.z = wz + 0.5;
        if (EntityTypes::byId(spawn.typeId) &&
            EntityTypes::byId(spawn.typeId)->identifier == "minecraft:slime") {
            // Java natural slime sizes: 1-3 (4 only via splitting).
            spawn.mobSize = 1 + static_cast<int>(random() % 3);
            spawn.variant = std::to_string(spawn.mobSize);
        }
        spawns.push_back(std::move(spawn));
    }
    // Drowned: one per water-biome chunk when a water column exists.
    if (drownedId >= 0 && !waterColumns.empty() &&
        static_cast<int>(random() % 100) < 60) {
        const auto& col = waterColumns.front();
        const int wx = chunkX * 16 + col[0];
        const int wz = chunkZ * 16 + col[1];
        PassiveAnimalSpawn spawn;
        spawn.entityId = nextId(wx ^ 0x27d4eb2f, wz);
        spawn.typeId = drownedId;
        spawn.x = wx + 0.5;
        spawn.y = static_cast<double>(col[2]) + 0.5;  // inside the water
        spawn.z = wz + 0.5;
        spawns.push_back(std::move(spawn));
    }
    return spawns;
}

std::vector<PassiveAnimalSpawn> generateEndMobSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks) {
    constexpr std::size_t expectedSize = 16u * 16u * 256u;
    if (chunkBlocks.size() != expectedSize) return {};

    std::uint32_t seed = static_cast<std::uint32_t>(worldSeed) ^
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(worldSeed) >> 32) ^
        static_cast<std::uint32_t>(chunkX * 0x9e3779b9u) ^
        static_cast<std::uint32_t>(chunkZ * 0x85ebca6bu);
    std::mt19937 random(seed);

    // Java EndBiome MONSTER: enderman is the only natural End mob we
    // register (endermite is not implemented).
    const auto endermanId = EntityTypes::registry().getId("minecraft:enderman");
    if (endermanId < 0) return {};

    // End stone surface columns with three air blocks above — endermen
    // are 2.9 blocks tall.
    std::vector<std::array<int, 3>> surfaceColumns;
    const std::uint16_t air = static_cast<std::uint16_t>(block::BlockId::AIR);
    for (int z = 1; z < 15; ++z) {
        for (int x = 1; x < 15; ++x) {
            for (int y = 127; y >= 1; --y) {
                const std::uint16_t block =
                    chunkBlocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                if (block == air) continue;
                if (block::Blocks::fromRawId(block).name == "minecraft:end_stone" &&
                    y + 3 <= 127 &&
                    chunkBlocks[(static_cast<std::size_t>(y + 1) * 16 + z) * 16 + x] == air &&
                    chunkBlocks[(static_cast<std::size_t>(y + 2) * 16 + z) * 16 + x] == air &&
                    chunkBlocks[(static_cast<std::size_t>(y + 3) * 16 + z) * 16 + x] == air) {
                    surfaceColumns.push_back({x, z, y});
                }
                break; // only the topmost solid matters
            }
        }
    }
    if (surfaceColumns.empty()) return {};
    std::shuffle(surfaceColumns.begin(), surfaceColumns.end(), random);

    std::vector<PassiveAnimalSpawn> spawns;
    const std::size_t count = std::min<std::size_t>(2, surfaceColumns.size());
    spawns.reserve(count);
    for (std::size_t index = 0; index < count; ++index) {
        const int localX = surfaceColumns[index][0];
        const int localZ = surfaceColumns[index][1];
        const int surfaceY = surfaceColumns[index][2];
        const int worldX = chunkX * 16 + localX;
        const int worldZ = chunkZ * 16 + localZ;
        std::uint32_t idHash = seed ^ static_cast<std::uint32_t>(worldX * 0x45d9f3b) ^
                               static_cast<std::uint32_t>(worldZ * 0x119de1f3);
        idHash ^= idHash >> 16;
        idHash *= 0x7feb352d;
        idHash ^= idHash >> 15;
        const std::int32_t entityId = 1000000000 + static_cast<std::int32_t>(idHash & 0x3fffffff);
        spawns.push_back({entityId, endermanId, worldX + 0.5,
                          static_cast<double>(surfaceY) + 1.0, worldZ + 0.5});
    }
    return spawns;
}

std::vector<PassiveAnimalSpawn> generateVillageSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks) {
    constexpr std::size_t expectedSize = 16u * 16u * 256u;
    if (chunkBlocks.size() != expectedSize) return {};

    const auto villagerId = EntityTypes::registry().getId("minecraft:villager");
    const auto golemId = EntityTypes::registry().getId("minecraft:iron_golem");
    if (villagerId < 0) return {};

    std::uint32_t seed = static_cast<std::uint32_t>(worldSeed) ^
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(worldSeed) >> 32) ^
        static_cast<std::uint32_t>(chunkX * 0x9e3779b9u) ^
        static_cast<std::uint32_t>(chunkZ * 0x85ebca6bu);
    std::mt19937 random(seed);

    // Village structure starts use Java's spaced grid: spacing 32,
    // separation 8, salt 10387312 (same as StructureManager/TemplateFeature).
    // A chunk belongs to a village when it sits within ~2 chunks (32
    // blocks) of any neighbouring region's start chunk.
    int bestDist = 100;
    for (int rz = -1; rz <= 1; ++rz) {
        for (int rx = -1; rx <= 1; ++rx) {
            const auto start = ::world::structure::StructureFeature::
                getSpacedStartChunk(worldSeed, chunkX + rx * 32, chunkZ + rz * 32,
                                    32, 8, 10387312);
            const int dx = std::abs(chunkX - start.first);
            const int dz = std::abs(chunkZ - start.second);
            bestDist = std::min(bestDist, std::max(dx, dz));
        }
    }
    // Java spawns villagers through village jigsaw pieces (the
    // village/*/villagers pool elements): a handful clustered at the
    // meeting point, never per chunk. Gate to the village start chunk
    // (bestDist == 0) so a whole village gets ~3-5 villagers total.
    if (bestDist != 0) return {};

    // Surface columns: topmost solid block with 3 air blocks above
    // (covers the 2.7-block golem). Village paths/gravel/grass all count.
    std::vector<std::array<int, 3>> surfaceColumns;
    const std::uint16_t air = static_cast<std::uint16_t>(block::BlockId::AIR);
    for (int z = 1; z < 15; ++z) {
        for (int x = 1; x < 15; ++x) {
            for (int y = 200; y >= 1; --y) {
                const std::uint16_t block =
                    chunkBlocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                if (block == air) continue;
                const std::string& name = block::Blocks::fromRawId(block).name;
                if (name == "minecraft:water" || name == "minecraft:lava" ||
                    name == "minecraft:leaves" || name == "minecraft:leaves2")
                    break;
                if (y + 3 <= 200 &&
                    chunkBlocks[(static_cast<std::size_t>(y + 1) * 16 + z) * 16 + x] == air &&
                    chunkBlocks[(static_cast<std::size_t>(y + 2) * 16 + z) * 16 + x] == air &&
                    chunkBlocks[(static_cast<std::size_t>(y + 3) * 16 + z) * 16 + x] == air) {
                    surfaceColumns.push_back({x, z, y});
                }
                break;
            }
        }
    }
    if (surfaceColumns.empty()) return {};
    // Nearest-to-centre first so the villager cluster lands by the
    // meeting point like Java's pool placement.
    std::sort(surfaceColumns.begin(), surfaceColumns.end(),
              [](const std::array<int, 3>& a, const std::array<int, 3>& b) {
                  return std::max(std::abs(a[0] - 8), std::abs(a[1] - 8)) <
                         std::max(std::abs(b[0] - 8), std::abs(b[1] - 8));
              });

    std::vector<PassiveAnimalSpawn> spawns;
    auto nextId = [&](int wx, int wz) {
        std::uint32_t idHash = seed ^ static_cast<std::uint32_t>(wx * 0x45d9f3b) ^
                               static_cast<std::uint32_t>(wz * 0x119de1f3);
        idHash ^= idHash >> 16;
        idHash *= 0x7feb352d;
        idHash ^= idHash >> 15;
        return 1000000000 + static_cast<std::int32_t>(idHash & 0x3fffffff);
    };

    // Villagers: Java's villagers pool places a few unemployed/nitwit
    // elements near the meeting point — 3-5 per village.
    const int villagerCount = 3 + static_cast<int>(random() % 3);
    for (int i = 0; i < villagerCount &&
                    i < static_cast<int>(surfaceColumns.size()); ++i) {
        const auto& col = surfaceColumns[static_cast<std::size_t>(i)];
        const int wx = chunkX * 16 + col[0];
        const int wz = chunkZ * 16 + col[1];
        spawns.push_back({nextId(wx, wz), villagerId, wx + 0.5,
                          static_cast<double>(col[2]) + 1.0, wz + 0.5});
    }

    // Iron golem: Java's common/iron_golem pool element places one near
    // the village centre — ~45% of villages get one.
    if (golemId >= 0 && !surfaceColumns.empty() &&
        static_cast<int>(random() % 100) < 45) {
        const auto& col = surfaceColumns.front();
        const int wx = chunkX * 16 + col[0];
        const int wz = chunkZ * 16 + col[1];
        spawns.push_back({nextId(wx ^ 0x5bd1e995, wz), golemId, wx + 0.5,
                          static_cast<double>(col[2]) + 1.0, wz + 0.5});
    }
    return spawns;
}

const EntityTypeDefinition* PassiveAnimalEntity::getType() const {
    return EntityTypes::byId(typeId_);
}

PassiveAnimalKind PassiveAnimalEntity::getKind() const {
    if (const auto* def = getType()) return def->kind;
    return PassiveAnimalKind::COW;
}

bool PassiveAnimalEntity::isFlying() const {
    const auto* def = getType();
    return def && def->flying;
}

PassiveAnimalEntity::PassiveAnimalEntity(int typeId, std::int32_t id,
                                         double x, double y, double z)
    : LivingEntity(id), typeId_(typeId),
      width_(0.6), height_(1.95),
      random_(static_cast<std::uint32_t>(id) * 2654435761u + 0x9e3779b9u) {
    if (const auto* def = EntityTypes::byId(typeId_)) {
        width_ = def->width;
        height_ = def->height;
        maxHealth_ = def->maxHealth;
    } else {
        maxHealth_ = 10.0f;
    }
    baseWidth_ = width_;
    baseHeight_ = height_;
    baseMaxHealth_ = maxHealth_;
    const auto* ctorType = getType();
    climbing_ = ctorType && ctorType->climbsWalls;
    health_ = maxHealth_;
    setPosition(x, y, z);
    groundY_ = y;
    // Fresh spawns settle onto the ground on the first tick — starting
    // onGround_ = false keeps the zero-velocity fast path from leaving
    // them hovering at spawn height.
    onGround_ = false;
    lastAnimX_ = x;
    lastAnimZ_ = z;
    initGoals();
}

int PassiveAnimalEntity::nextInt(int bound) {
    if (bound <= 0) return 0;
    return std::uniform_int_distribution<int>(0, bound - 1)(random_);
}

void PassiveAnimalEntity::setMobSize(int size) {
    const auto* type = getType();
    if (!type ||
        (type->identifier != "minecraft:slime" &&
         type->identifier != "minecraft:magma_cube")) return;
    mobSize_ = std::clamp(size, 1, 4);
    // Java SlimeEntity.setSize: width/height scale linearly with size,
    // maxHealth = size^2 (small=1 ... large=16). Registered dims are the
    // size-1 box so multiplying by size gives Java's dimensions.
    width_ = baseWidth_ * mobSize_;
    height_ = baseHeight_ * mobSize_;
    maxHealth_ = static_cast<float>(mobSize_ * mobSize_);
    // Java setSize refills health to the new max (spawn/split only).
    health_ = maxHealth_;
}

void PassiveAnimalEntity::applyMobEffect(::effect::Id id, int amplifier,
                                         int durationTicks) {
    ::effect::apply(mobEffects_, id, amplifier, durationTicks);
}

bool PassiveAnimalEntity::hasMobEffect(::effect::Id id) const {
    return ::effect::find(mobEffects_, id) != nullptr;
}

void PassiveAnimalEntity::initGoals() {
    // Mirrors AnimalEntity.initGoals / SheepEntity.initGoals goal priorities.
    const auto* type = getType();
    const std::string& id = type ? type->identifier : std::string{};
    if (id == "minecraft:blaze") {
        // Java BlazeEntity: hovers around its spawn and attacks with
        // fireballs (the shot itself is driven by the server).
        goalSelector_.add(2, std::make_unique<ai::BlazeGoal>(*this));
        goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 8.0f));
        goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
        return;
    }
    if (id == "minecraft:enderman") {
        // Java EndermanEntity: neutral until stared at, then hostile.
        goalSelector_.add(1, std::make_unique<ai::EndermanGoal>(*this));
        goalSelector_.add(6, std::make_unique<ai::WanderAroundFarGoal>(*this, 1.0));
        goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 6.0f));
        goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
        return;
    }
    if (id == "minecraft:small_fireball" ||
        id == "minecraft:dragon_fireball" ||
        id == "minecraft:arrow") {
        // Projectile: FireballEntity/ArrowEntity::tickWithCollision
        // drives motion; no goals.
        return;
    }
    if (id == "minecraft:iron_golem") {
        // Java IronGolemEntity: hunts hostile mobs; otherwise wanders.
        goalSelector_.add(1, std::make_unique<ai::GolemGoal>(*this));
        goalSelector_.add(6, std::make_unique<ai::WanderAroundFarGoal>(*this, 1.0));
        goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 6.0f));
        goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
        return;
    }
    if (id == "minecraft:villager") {
        // Java VillagerEntity brain: work-seeking outranks wandering —
        // unemployed villagers walk to an unclaimed job site (POI) and
        // claim it. Zombie villagers never had professions.
        if (id == "minecraft:villager") {
            goalSelector_.add(2, std::make_unique<ai::AcquireJobSiteGoal>(*this));
            // Java OpenDoorsTask (priority-0 brain task): villagers swing
            // wooden doors open while pathing and close them behind.
            goalSelector_.add(3, std::make_unique<ai::DoorInteractGoal>(*this));
        }
        goalSelector_.add(6, std::make_unique<ai::WanderAroundFarGoal>(*this, 0.6));
        goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 6.0f));
        goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
        return;
    }
    // Hostile mobs (Category::Monster): Java MobEntity goal tables.
    // Speeds are steer-velocity blocks/tick (~Java movement speeds);
    // damage/reach/cooldown approximate the per-mob attack attributes.
    if (const auto* typeDef = getType();
        typeDef && typeDef->category ==
            EntityTypeDefinition::Category::Monster) {
        const std::string& mid = typeDef->identifier;
        // effect::Id values (include/effect/StatusEffect.h).
        constexpr int kHunger = static_cast<int>(::effect::Id::HUNGER);
        constexpr int kPoison = static_cast<int>(::effect::Id::POISON);
        constexpr int kWither = static_cast<int>(::effect::Id::WITHER);
        constexpr int kSlowness = static_cast<int>(::effect::Id::SLOWNESS);
        auto melee = [&](double speed, float dmg, double reach, int cd,
                         int fx = -1, int fxAmp = 0, int fxTicks = 0,
                         double aggro = 20.0) {
            goalSelector_.add(2, std::make_unique<ai::HostileMeleeGoal>(
                *this, speed, dmg, reach, cd, fx, fxAmp, fxTicks, aggro));
        };
        auto lookGoals = [&]() {
            goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 8.0f));
            goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
        };
        if (mid == "minecraft:zombie" || mid == "minecraft:drowned" ||
            mid == "minecraft:zombie_villager") {
            melee(0.25, 3.0f, 1.9, 20);
        } else if (mid == "minecraft:husk") {
            // Java HuskEntity: hunger effect on hit (30s).
            melee(0.25, 3.0f, 1.9, 20, kHunger, 0, 600);
        } else if (mid == "minecraft:skeleton") {
            goalSelector_.add(2, std::make_unique<ai::HostileRangedGoal>(
                *this, 0.25, 40, -1, 0, 0, 3.0f, 10.0));
        } else if (mid == "minecraft:stray") {
            // Java StrayEntity: arrows inflict slowness (7s).
            goalSelector_.add(2, std::make_unique<ai::HostileRangedGoal>(
                *this, 0.25, 40, kSlowness, 0, 140, 3.0f, 10.0));
        } else if (mid == "minecraft:creeper") {
            goalSelector_.add(2, std::make_unique<ai::CreeperFuseGoal>(*this));
        } else if (mid == "minecraft:spider" || mid == "minecraft:cave_spider") {
            // Java SpiderEntity: melee + leap; cave spider adds poison.
            melee(mid == "minecraft:cave_spider" ? 0.3 : 0.28,
                  mid == "minecraft:cave_spider" ? 2.0f : 3.0f, 2.0, 20,
                  mid == "minecraft:cave_spider" ? kPoison : -1,
                  mid == "minecraft:cave_spider" ? 1 : 0,
                  mid == "minecraft:cave_spider" ? 100 : 0);
            goalSelector_.add(1, std::make_unique<ai::MobLeapGoal>(*this));
        } else if (mid == "minecraft:slime" || mid == "minecraft:magma_cube") {
            // Java SlimeEntity: hop-only movement + contact damage.
            goalSelector_.add(2, std::make_unique<ai::SlimeHopGoal>(*this));
        } else if (mid == "minecraft:witch") {
            goalSelector_.add(2, std::make_unique<ai::WitchPotionGoal>(*this));
        } else if (mid == "minecraft:phantom" || mid == "minecraft:vex") {
            goalSelector_.add(2, std::make_unique<ai::PhantomSwoopGoal>(*this));
        } else if (mid == "minecraft:wither_skeleton") {
            // Java WitherSkeletonEntity: wither effect on hit.
            melee(0.24, 4.0f, 2.0, 20, kWither, 1, 200);
        } else if (mid == "minecraft:pillager") {
            goalSelector_.add(2, std::make_unique<ai::HostileRangedGoal>(
                *this, 0.25, 30, -1, 0, 0, 3.0f, 10.0));
        } else if (mid == "minecraft:vindicator") {
            melee(0.35, 8.0f, 2.2, 20);
        } else if (mid == "minecraft:evoker") {
            // Java evoker is a spellcaster; melee is the playable
            // approximation until fang/wolf AI lands.
            melee(0.23, 6.0f, 2.0, 20);
        } else if (mid == "minecraft:illusioner") {
            goalSelector_.add(2, std::make_unique<ai::HostileRangedGoal>(
                *this, 0.25, 30, -1, 0, 0, 3.0f, 10.0));
        } else if (mid == "minecraft:ravager") {
            melee(0.3, 10.0f, 2.6, 20, -1, 0, 0, 16.0);
        } else {
            // Unknown monster: generic melee fallback.
            melee(0.25, 3.0f, 1.9, 20);
        }
        lookGoals();
        return;
    }
    goalSelector_.add(1, std::make_unique<ai::EscapeDangerGoal>(*this, 1.25));
    if (getKind() == PassiveAnimalKind::SHEEP) {
        goalSelector_.add(5, std::make_unique<ai::EatGrassGoal>(*this));
    }
    goalSelector_.add(6, std::make_unique<ai::WanderAroundFarGoal>(*this, 1.0));
    goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 6.0f));
    goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
}

void PassiveAnimalEntity::tick() {
    tickWithCollision([this](const Math::Box& box) {
        return box.y1 < groundY_ - 1.0e-7;
    });
}

void PassiveAnimalEntity::tickWithCollision(const std::function<bool(const Math::Box&)>& collides,
                                            const ai::AiContext& context) {
    tickStatusEffects();
    if (dead_) return;
    // Java Entity.baseTick: below y = -64 the void deals 4.0
    // OUT_OF_WORLD damage per tick in every dimension (the End's void
    // floor). Without it, mobs that wander off a floating island fall
    // forever.
    if (y_ < -64.0) {
        damage(4.0f);
        if (dead_) return;
    }

    // AI goals write their steering intent for this tick, then it is merged
    // into the physics velocity so knockback momentum can still carry over.
    steerX_ = 0.0;
    steerY_ = 0.0;
    steerZ_ = 0.0;
    jumpRequested_ = false;
    const double pendingJumpPower = jumpPower_;
    jumpPower_ = -1.0;
    goalSelector_.tick(context);
    velocityX_ = steerX_ + velocityX_ * 0.6;
    velocityZ_ = steerZ_ + velocityZ_ * 0.6;
    if (isFlying()) velocityY_ = steerY_ + velocityY_ * 0.6;
    if (jumpRequested_ && onGround_)
        velocityY_ = pendingJumpPower > 0.0 ? pendingJumpPower : 0.42;

    // Water detection (Java Entity.isTouchingWater): feet or mid-body in
    // water -> swim physics instead of gravity (drowned, zombies, etc.).
    inWater_ = false;
    if (context.getBlockId) {
        const std::uint16_t waterId =
            static_cast<std::uint16_t>(block::BlockId::WATER);
        const int bx = static_cast<int>(std::floor(x_));
        const int bz = static_cast<int>(std::floor(z_));
        const int by = static_cast<int>(std::floor(y_));
        inWater_ = context.getBlockId(bx, by, bz) == waterId ||
                   context.getBlockId(bx, by + 1, bz) == waterId;
    }
    const bool swimming = inWater_ && !isFlying();
    if (swimming) {
        // Java water travel: steerY drives vertical motion; gentle sink
        // when idle so mobs don't hover.
        velocityY_ = steerY_ * 1.5 + velocityY_ * 0.8 - 0.015;
        if (std::abs(velocityY_) < 0.02) velocityY_ = -0.02;
    }

    // Java Entity.isAffectedByDaylight: undead mobs burn in the sun.
    // The hook already gates on dimension + daytime + sky exposure.
    if (!inWater_ && context.exposedToDaylight) {
        static const std::unordered_set<std::string> kBurnTypes = {
            "minecraft:zombie", "minecraft:skeleton", "minecraft:stray",
            "minecraft:zombie_villager",
        };
        if (const auto* type = getType();
            type && kBurnTypes.count(type->identifier) != 0 &&
            context.exposedToDaylight(x_, y_, z_)) {
            setBurnTicks(160);
        }
    }

    // Zero-velocity fast path only applies while grounded (or flying —
    // flyers hover by design): an airborne ground mob with no velocity
    // (fresh teleport, spawn, mid-air stop) must still run gravity and
    // the ground probe or it hovers forever.
    if (velocityX_ == 0.0 && velocityY_ == 0.0 && velocityZ_ == 0.0 &&
        (onGround_ || isFlying())) return;

    const auto boundsAt = [&](double x, double y, double z) {
        return Math::Box(x - width_ * 0.5, y, z - width_ * 0.5,
                         x + width_ * 0.5, y + height_, z + width_ * 0.5);
    };
    double nextX = x_ + velocityX_;
    bool blockedX = false;
    if (collides(boundsAt(nextX, y_, z_))) {
        nextX = x_;
        velocityX_ = 0.0;
        blockedX = true;
    }
    double nextZ = z_ + velocityZ_;
    bool blockedZ = false;
    if (collides(boundsAt(nextX, y_, nextZ))) {
        nextZ = z_;
        velocityZ_ = 0.0;
        blockedZ = true;
    }
    // Flying types (Java FlyingEntity, e.g. ghast) ignore gravity and hold
    // their hover height; only horizontal collision applies.
    const bool flying = isFlying();
    double nextY = y_ + velocityY_;
    bool landed = false;
    if (flying || swimming) {
        // Flying/swimming types ignore gravity; steerY drives altitude.
        if (collides(boundsAt(nextX, nextY, nextZ))) {
            nextY = y_;
            velocityY_ = 0.0;
        }
    } else if (collides(boundsAt(nextX, nextY, nextZ))) {
        landed = velocityY_ < 0.0;
        nextY = y_;
        velocityY_ = 0.0;
    }
    // Java SpiderEntity.climbing: pressed against a wall, climb upward
    // instead of stopping. Headroom check uses the full mob box.
    if (climbing_ && !flying && (blockedX || blockedZ) &&
        !collides(boundsAt(nextX, nextY + 0.15, nextZ))) {
        nextY = nextY + 0.15;
        velocityY_ = 0.0;
        landed = false;
    }
    setPosition(nextX, nextY, nextZ);
    onGround_ = (flying || swimming)
        ? collides(boundsAt(x_, y_ - 0.05, z_))
        : (landed || collides(boundsAt(x_, y_ - 0.05, z_)));
    if (!flying && !swimming && !onGround_) velocityY_ = (velocityY_ - 0.08) * 0.98;
    // Mirrors LivingEntity travel friction: slipperiness * 0.91 on ground,
    // 0.91 in air (slipperiness defaults to the vanilla 0.6).
    float slipperiness = 0.6f;
    if (context.getSlipperiness) {
        slipperiness = context.getSlipperiness(boundsAt(x_, y_, z_));
    }
    const float friction = onGround_ ? 0.91f * slipperiness : 0.91f;
    velocityX_ *= friction;
    velocityZ_ *= friction;
    if (std::abs(velocityX_) < 0.003) velocityX_ = 0.0;
    if (std::abs(velocityZ_) < 0.003) velocityZ_ = 0.0;
}

bool PassiveAnimalEntity::isFireImmune() const {
    // Java EntityType.makeFireImmune registrations that exist as
    // PassiveAnimalEntity types.
    static const std::unordered_set<std::string> kImmune = {
        "minecraft:blaze", "minecraft:ender_dragon", "minecraft:ghast",
        "minecraft:magma_cube", "minecraft:zombie_pigman",
        "minecraft:shulker", "minecraft:vex", "minecraft:wither",
        "minecraft:wither_skeleton",
    };
    const auto* type = getType();
    return type && kImmune.count(type->identifier) != 0;
}

void PassiveAnimalEntity::tickStatusEffects() {
    if (hurtTime_ > 0) --hurtTime_;
    if (fleeTime_ > 0) --fleeTime_;
    if (eatingGrassTimer_ > 0) --eatingGrassTimer_;
    // Java LivingEntity.baseTick status effects on mobs: poison ticks
    // 1 damage per 25 ticks (every 1.25s), wither every 20 (1s);
    // hunger/other effects have no damage component on mobs.
    if (burnDamageEnabled_ && !mobEffects_.empty()) {
        for (auto& fx : mobEffects_) {
            if (fx.durationTicks > 0) --fx.durationTicks;
        }
        mobEffects_.erase(
            std::remove_if(mobEffects_.begin(), mobEffects_.end(),
                [](const effect::ActiveEffect& fx) {
                    return fx.durationTicks == 0;
                }),
            mobEffects_.end());
        if (++mobEffectClock_ >= 20) {
            mobEffectClock_ = 0;
            if (effect::find(mobEffects_, effect::Id::WITHER))
                damage(1.0f);
        }
        if (++mobEffectClock2_ >= 25) {
            mobEffectClock2_ = 0;
            if (effect::find(mobEffects_, effect::Id::POISON))
                damage(1.0f);
        }
    }
    // Java Entity.baseTick fire damage: 1 damage per second on fire.
    if (burnTicks_ > 0) {
        --burnTicks_;
        if (burnDamageEnabled_ && ++burnDamageClock_ >= 20) {
            burnDamageClock_ = 0;
            damage(1.0f);
        }
    } else {
        burnDamageClock_ = 0;
    }
}

void PassiveAnimalEntity::updateWalkAnimationNet(float speed) {
    // Server-authoritative displacement: skip the position-delta probe so
    // network easing corrections can't register as limb swing.
    walkPhase_ += speed * 1.9f;
    if (walkPhase_ > 6.2831853f) walkPhase_ -= 6.2831853f;
    walkSwing_ = static_cast<float>(std::clamp(speed / 0.18f, 0.0f, 1.0f));
}

void PassiveAnimalEntity::triggerEmote(const std::string& emote) {
    emote_ = emote;
    emoteStart_ = std::chrono::steady_clock::now();
}

float PassiveAnimalEntity::getEmoteSeconds() const {
    // Java sayNo(): head roll lasts 40 ticks = 2 seconds.
    if (emote_.empty() || emote_ != "no") return -1.0f;
    const double elapsed = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - emoteStart_).count();
    return elapsed < 2.0 ? static_cast<float>(elapsed) : -1.0f;
}

void PassiveAnimalEntity::updateWalkAnimation() {
    const double dx = x_ - lastAnimX_;
    const double dz = z_ - lastAnimZ_;
    lastAnimX_ = x_;
    lastAnimZ_ = z_;
    const double speed = std::sqrt(dx * dx + dz * dz);
    walkPhase_ += static_cast<float>(speed * 1.9);
    if (walkPhase_ > 6.2831853f) walkPhase_ -= 6.2831853f;
    walkSwing_ = static_cast<float>(std::clamp(speed / 0.18, 0.0, 1.0));

    updateDragonAnimation(static_cast<float>(speed));
}

void PassiveAnimalEntity::updateDragonAnimation(float speed) {
    // Ender dragon: Java EnderDragonEntity.tickMovement keeps a 64-entry
    // ring of (yaw, y) samples at the entity tick rate (~20 Hz) plus a
    // flap-phase accumulator. Sample on the same cadence here.
    const auto* type = getType();
    if (!type || type->identifier != "minecraft:ender_dragon") return;
    // Java's sitting phases (LANDING/HOVER/perch) hold the dragon
    // nearly stationary over the fountain; detect that locally
    // since phase state isn't synced to the client.
    dragonSitting_ = speed < 0.1 &&
        std::abs(x_) < 8.0 && std::abs(z_) < 8.0;
    const auto now = std::chrono::steady_clock::now();
    if (dragonLastSample_.time_since_epoch().count() == 0 ||
        now - dragonLastSample_ >= std::chrono::milliseconds(50)) {
        dragonPrevFlap_ = dragonFlap_;
        // Java: sitting phases advance flapPhase by 0.1/tick; flying
        // phases use a velocity-scaled increment (~0.005-0.05/tick).
        dragonFlap_ += dragonSitting_ ? 0.1f : 0.03f;
        if (dragonFlap_ > 1.0e6f) dragonFlap_ -= 1.0e6f;
        dragonLastSample_ = now;
        if (dragonHistoryIndex_ < 0) {
            for (int i = 0; i < 64; ++i) {
                dragonHistory_[i] = {getYaw(), getY()};
            }
            dragonHistoryIndex_ = 0;
        } else {
            dragonHistoryIndex_ = (dragonHistoryIndex_ + 1) & 63;
            dragonHistory_[dragonHistoryIndex_] = {getYaw(), getY()};
        }
    }
}

void PassiveAnimalEntity::dragonPosAt(int index, float alpha,
                                      double& yaw, double& y) const {
    if (dragonHistoryIndex_ < 0) {
        yaw = getYaw();
        y = getY();
        return;
    }
    // Java method_6817: j = (posIndex - i) & 63 is the newest of the pair,
    // k = j - 1 the older one; f = 1 - delta lerps j -> k. Our alpha is
    // the fraction toward the newest sample, so weight on k is 1-alpha.
    const int j = (dragonHistoryIndex_ - index) & 63;
    const int k = (dragonHistoryIndex_ - index - 1) & 63;
    const auto& a = dragonHistory_[j];
    const auto& b = dragonHistory_[k];
    double yawDelta = b.yaw - a.yaw;
    while (yawDelta > 180.0) yawDelta -= 360.0;
    while (yawDelta < -180.0) yawDelta += 360.0;
    const double w = static_cast<double>(1.0f - alpha);
    yaw = a.yaw + yawDelta * w;
    y = a.y + (b.y - a.y) * w;
    while (yaw > 180.0) yaw -= 360.0;
    while (yaw < -180.0) yaw += 360.0;
}

Math::Box PassiveAnimalEntity::getBoundingBox() const {
    return Math::Box(x_ - width_ * 0.5, y_, z_ - width_ * 0.5,
                     x_ + width_ * 0.5, y_ + height_, z_ + width_ * 0.5);
}

bool PassiveAnimalEntity::damage(float amount) {
    if (dead_ || amount <= 0.0f) return false;
    setHealth(health_ - amount);
    hurtTime_ = 10;
    if (!isAlive()) {
        dead_ = true;
        if (!lootDropHandled_) {
            lootDropHandled_ = true;
            dropLoot();
        }
    }
    return true;
}

void PassiveAnimalEntity::applyKnockback(double impulseX, double strength, double impulseZ) {
    if (dead_ || strength <= 0.0) return;
    velocityX_ = velocityX_ * 0.5 + impulseX;
    velocityZ_ = velocityZ_ * 0.5 + impulseZ;
    if (onGround_) velocityY_ = std::min(0.4, velocityY_ * 0.5 + strength);
    const double length = std::hypot(impulseX, impulseZ);
    if (length > 1.0e-4) {
        fleeDirX_ = impulseX / length;
        fleeDirZ_ = impulseZ / length;
        fleeTime_ = 60;
    }
}

void PassiveAnimalEntity::applyServerHit(float health, bool dead, double x, double y, double z,
                                         double velocityX, double velocityY, double velocityZ) {
    health_ = std::clamp(health, 0.0f, maxHealth_);
    dead_ = dead || health_ <= 0.0f;
    setPosition(x, y, z);
    velocityX_ = velocityX;
    velocityY_ = velocityY;
    velocityZ_ = velocityZ;
    if (!dead_) {
        hurtTime_ = 10;
        const double length = std::hypot(velocityX, velocityZ);
        if (length > 1.0e-4) {
            fleeDirX_ = velocityX / length;
            fleeDirZ_ = velocityZ / length;
            fleeTime_ = 60;
        }
    }
    onGround_ = y_ <= groundY_;
}

void PassiveAnimalEntity::dropLoot() {
    // Loot drops are intentionally left as a stub until item entities exist.
}

} // namespace entity
