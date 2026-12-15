#include "entity/PassiveAnimalEntity.h"

#include "entity/HorseEntity.h"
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
#include "entity/ai/goal/TemptGoal.h"
#include "entity/ai/goal/SwimGoal.h"
#include "entity/ai/goal/AvoidSunlightGoal.h"
#include "entity/ai/goal/MoveGoals.h"
#include "entity/ai/goal/TargetGoals.h"
#include "entity/ai/goal/VillageGoals.h"
#include "entity/ai/AiContext.h"
#include "world/structure/StructureFeature.h"
#include "world/gen/NetherBiomeRegistry.h"
#include "world/gen/BiomeRegistry.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>
#include <unordered_set>

namespace entity {

namespace {

using SpawnEntry = std::pair<std::string, int>; // entity id, weight

// Java OverworldBiome CREATURE spawn entries (SpawnEntry weight, min,
// max group size) — we only need the weight for our per-chunk bake.
// Biomes absent from the table (oceans, rivers, badlands, stone shores…)
// spawn no passive animals, matching Java.
const std::vector<SpawnEntry>& spawnTableForBiome(const std::string& name) {
    static const std::vector<SpawnEntry> kLivestock = {
        {"minecraft:sheep", 12}, {"minecraft:pig", 10},
        {"minecraft:chicken", 10}, {"minecraft:cow", 8}};
    static const std::vector<SpawnEntry> kForest = {
        {"minecraft:sheep", 12}, {"minecraft:pig", 10},
        {"minecraft:chicken", 10}, {"minecraft:cow", 8},
        {"minecraft:wolf", 5}};
    static const std::vector<SpawnEntry> kFlowerForest = {
        {"minecraft:sheep", 12}, {"minecraft:pig", 10},
        {"minecraft:chicken", 10}, {"minecraft:cow", 8},
        {"minecraft:rabbit", 4}};
    static const std::vector<SpawnEntry> kPlains = {
        {"minecraft:sheep", 12}, {"minecraft:pig", 10},
        {"minecraft:chicken", 10}, {"minecraft:cow", 8},
        {"minecraft:horse", 5}, {"minecraft:donkey", 1}};
    static const std::vector<SpawnEntry> kSavanna = {
        {"minecraft:sheep", 12}, {"minecraft:pig", 10},
        {"minecraft:chicken", 10}, {"minecraft:cow", 8},
        {"minecraft:horse", 1}, {"minecraft:donkey", 1}};
    static const std::vector<SpawnEntry> kSavannaPlateau = {
        {"minecraft:sheep", 12}, {"minecraft:pig", 10},
        {"minecraft:chicken", 10}, {"minecraft:cow", 8},
        {"minecraft:horse", 1}, {"minecraft:donkey", 1},
        {"minecraft:llama", 8}};
    static const std::vector<SpawnEntry> kTaiga = {
        {"minecraft:sheep", 12}, {"minecraft:pig", 10},
        {"minecraft:chicken", 10}, {"minecraft:cow", 8},
        {"minecraft:wolf", 8}, {"minecraft:rabbit", 4}};
    // Fox/parrot aren't registered yet — their Java entries are omitted.
    static const std::vector<SpawnEntry> kMountains = {
        {"minecraft:sheep", 12}, {"minecraft:pig", 10},
        {"minecraft:chicken", 10}, {"minecraft:cow", 8},
        {"minecraft:llama", 5}};
    static const std::vector<SpawnEntry> kJungle = {
        {"minecraft:sheep", 12}, {"minecraft:pig", 10},
        {"minecraft:chicken", 10}, {"minecraft:cow", 8},
        {"minecraft:panda", 1}};
    static const std::vector<SpawnEntry> kBambooJungle = {
        {"minecraft:sheep", 12}, {"minecraft:pig", 10},
        {"minecraft:chicken", 10}, {"minecraft:cow", 8},
        {"minecraft:panda", 80}};
    static const std::vector<SpawnEntry> kJungleEdge = {
        {"minecraft:sheep", 12}, {"minecraft:pig", 10},
        {"minecraft:chicken", 10}, {"minecraft:cow", 8}};
    static const std::vector<SpawnEntry> kDesert = {
        {"minecraft:rabbit", 4}};
    static const std::vector<SpawnEntry> kBeach = {
        {"minecraft:turtle", 5}};
    static const std::vector<SpawnEntry> kMushroom = {
        {"minecraft:mooshroom", 8}};
    static const std::vector<SpawnEntry> kSnowy = {
        {"minecraft:rabbit", 10}, {"minecraft:polar_bear", 1}};
    static const std::vector<SpawnEntry> kFrozenOcean = {
        {"minecraft:polar_bear", 1}};
    static const std::vector<std::pair<const char*, const std::vector<SpawnEntry>*>> kMap = {
        {"plains", &kPlains}, {"sunflower_plains", &kPlains},
        {"forest", &kForest}, {"birch_forest", &kForest},
        {"birch_forest_hills", &kForest}, {"dark_forest", &kForest},
        {"dark_forest_hills", &kForest}, {"wooded_hills", &kForest},
        {"tall_birch_forest", &kForest}, {"tall_birch_hills", &kForest},
        {"flower_forest", &kFlowerForest},
        {"taiga", &kTaiga}, {"taiga_hills", &kTaiga},
        {"taiga_mountains", &kTaiga}, {"snowy_taiga", &kTaiga},
        {"snowy_taiga_hills", &kTaiga}, {"snowy_taiga_mountains", &kTaiga},
        {"giant_tree_taiga", &kTaiga}, {"giant_tree_taiga_hills", &kTaiga},
        {"giant_spruce_taiga", &kTaiga}, {"giant_spruce_taiga_hills", &kTaiga},
        {"mountains", &kMountains}, {"mountain_edge", &kMountains},
        {"gravelly_mountains", &kMountains},
        {"modified_gravelly_mountains", &kMountains},
        {"wooded_mountains", &kMountains},
        {"jungle", &kJungle}, {"jungle_hills", &kJungle},
        {"bamboo_jungle", &kBambooJungle}, {"bamboo_jungle_hills", &kBambooJungle},
        {"jungle_edge", &kJungleEdge}, {"modified_jungle", &kJungleEdge},
        {"modified_jungle_edge", &kJungleEdge},
        {"savanna", &kSavanna}, {"shattered_savanna", &kSavanna},
        {"savanna_plateau", &kSavannaPlateau},
        {"shattered_savanna_plateau", &kSavannaPlateau},
        {"swamp", &kLivestock}, {"swamp_hills", &kLivestock},
        {"desert", &kDesert}, {"desert_hills", &kDesert},
        {"desert_lakes", &kDesert},
        {"beach", &kBeach},
        {"mushroom_fields", &kMushroom}, {"mushroom_field_shore", &kMushroom},
        {"ice_spikes", &kSnowy}, {"snowy_tundra", &kSnowy},
        {"snowy_mountains", &kSnowy},
        {"frozen_ocean", &kFrozenOcean}, {"deep_frozen_ocean", &kFrozenOcean},
    };
    for (const auto& [biome, table] : kMap)
        if (name == biome) return *table;
    static const std::vector<SpawnEntry> kEmpty;
    return kEmpty;
}

// Java animal spawn ground rule: grass-family soil or snow cover.
bool isAnimalSpawnGround(const std::string& name) {
    return name == "minecraft:grass_block" || name == "minecraft:dirt" ||
           name == "minecraft:podzol" || name == "minecraft:mycelium" ||
           name == "minecraft:coarse_dirt" || name == "minecraft:rooted_dirt" ||
           name == "minecraft:farmland" || name == "minecraft:grass_path" ||
           name == "minecraft:snow" || name == "minecraft:snow_block";
}

} // namespace

std::vector<PassiveAnimalSpawn> generatePassiveAnimalSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks,
    const std::vector<std::uint8_t>* chunkBiomes) {
    constexpr std::size_t expectedSize = 16u * 16u * 256u;
    if (chunkBlocks.size() != expectedSize) return {};
    const bool hasBiomes =
        chunkBiomes && chunkBiomes->size() == 16u * 16u;

    std::uint32_t seed = static_cast<std::uint32_t>(worldSeed) ^
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(worldSeed) >> 32) ^
        static_cast<std::uint32_t>(chunkX * 0x9e3779b9u) ^
        static_cast<std::uint32_t>(chunkZ * 0x85ebca6bu);
    std::mt19937 random(seed);
    std::vector<std::array<int, 3>> grassColumns;
    const std::uint16_t airId =
        static_cast<std::uint16_t>(block::BlockId::AIR);
    // Java spawn-space rule: the two blocks above the ground must be free
    // of fluids and full-collision blocks. Passable decor (flowers, grass,
    // snow layers) still allows spawning; water/lava/solid reject it —
    // this keeps animals off submerged dirt/riverbeds.
    auto spaceBlockOk = [&](int z, int x, int yy) {
        if (yy > 255) return false;
        const std::uint16_t b =
            chunkBlocks[(static_cast<std::size_t>(yy) * 16 + z) * 16 + x];
        if (b == airId) return true;
        const auto& def = block::Blocks::fromRawId(b);
        return !def.solid && def.name != "minecraft:water" &&
               def.name != "minecraft:lava";
    };
    for (int z = 1; z < 15; ++z) {
        for (int x = 1; x < 15; ++x) {
            for (int y = 254; y >= 1; --y) {
                const std::uint16_t block = chunkBlocks[(static_cast<std::size_t>(y) * 16 + z) * 16 + x];
                if (block == airId ||
                    block == static_cast<std::uint16_t>(block::BlockId::WATER)) continue;
                if (isAnimalSpawnGround(
                        block::Blocks::fromRawId(block).name) &&
                    spaceBlockOk(z, x, y + 1) && spaceBlockOk(z, x, y + 2)) {
                    grassColumns.push_back({x, z, y + 1});
                }
                break;
            }
        }
    }
    if (grassColumns.empty()) return {};
    std::shuffle(grassColumns.begin(), grassColumns.end(), random);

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
        // Java biome CREATURE table: weighted pick per spawn column's biome.
        int typeId = -1;
        if (hasBiomes) {
            const std::string& biomeName =
                world::gen::BiomeRegistry::fromRawId(
                    (*chunkBiomes)[static_cast<std::size_t>(localZ) * 16 + localX]).name;
            const auto& table = spawnTableForBiome(biomeName);
            if (!table.empty()) {
                int total = 0;
                for (const auto& e : table) total += e.second;
                int pick = total > 1 ? static_cast<int>(random() % total) : 0;
                for (const auto& e : table) {
                    pick -= e.second;
                    if (pick < 0) {
                        typeId = EntityTypes::idForIdentifier(e.first);
                        break;
                    }
                }
            }
        } else {
            // Legacy callers without biome data keep the old uniform pick.
            const auto spawnableIds = EntityTypes::typeIdsInSpawnGroup(
                EntityTypeDefinition::SpawnGroup::OverworldPassive);
            typeId = spawnableIds.empty()
                ? static_cast<int>(PassiveAnimalKind::COW)
                : spawnableIds[random() % spawnableIds.size()];
        }
        if (typeId < 0) continue; // biome spawns nothing here
        PassiveAnimalSpawn spawn{entityId, typeId, worldX + 0.5,
                                 static_cast<double>(localY), worldZ + 0.5};
        // Java HorseEntity rolls colour/markings into VARIANT at spawn —
        // carry it on the spawn packet's variant channel
        // ("<variantInt>/<saddled>/<armorItemId>").
        if (const auto* def = EntityTypes::byId(typeId);
            def && (def->identifier == "minecraft:horse" ||
                    def->identifier == "minecraft:donkey" ||
                    def->identifier == "minecraft:mule" ||
                    def->identifier == "minecraft:llama")) {
            spawn.variant = std::to_string(HorseEntity::rollVariantInt(random)) +
                            "/0/0";
        }
        spawns.push_back(std::move(spawn));
    }
    return spawns;
}

std::vector<PassiveAnimalSpawn> generateNetherMobSpawns(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::vector<std::uint16_t>& chunkBlocks,
    const std::vector<std::uint8_t>* chunkBiomes) {
    constexpr std::size_t expectedSize = 16u * 16u * 256u;
    if (chunkBlocks.size() != expectedSize) return {};

    std::uint32_t seed = static_cast<std::uint32_t>(worldSeed) ^
        static_cast<std::uint32_t>(static_cast<std::uint64_t>(worldSeed) >> 32) ^
        static_cast<std::uint32_t>(chunkX * 0x9e3779b9u) ^
        static_cast<std::uint32_t>(chunkZ * 0x85ebca6bu);
    std::mt19937 random(seed);

    auto biomeIdAt = [&](int localX, int localZ) -> std::uint8_t {
        if (!chunkBiomes || chunkBiomes->size() != 16 * 16)
            return static_cast<std::uint8_t>(world::gen::NetherBiomeId::NetherWastes);
        return (*chunkBiomes)[static_cast<std::size_t>(localZ) * 16 + localX];
    };

    // Java NetherBiome MONSTER entries weighted zombie pigman 100 / ghast
    // 50 / piglin 15 in Nether Wastes — sample those weights on valid
    // netherrack surfaces (the local Nether biome registry uses one Nether
    // biome id rather than Java's separate Nether Wastes/Crimson Forest ids).
    const auto pigmanId = EntityTypes::registry().getId("minecraft:zombie_pigman");
    const auto ghastId = EntityTypes::registry().getId("minecraft:ghast");
    const auto piglinId = EntityTypes::registry().getId("minecraft:piglin");
    const auto hoglinId = EntityTypes::registry().getId("minecraft:hoglin");
    const auto skeletonId = EntityTypes::registry().getId("minecraft:skeleton");
    const auto endermanId = EntityTypes::registry().getId("minecraft:enderman");
    const auto magmaCubeId = EntityTypes::registry().getId("minecraft:magma_cube");
    if (pigmanId < 0 || ghastId < 0 || piglinId < 0) return {};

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
                // Biome surfaces expose Java names when registered; otherwise
                // netherrack/soul-sand fallback columns remain valid.
                const bool validNetherSurface =
                    name == "minecraft:netherrack" ||
                    name == "minecraft:soul_sand" ||
                    name == "minecraft:soul_soil" ||
                    name == "minecraft:crimson_nylium" ||
                    name == "minecraft:warped_nylium" ||
                    name == "minecraft:basalt" ||
                    name == "minecraft:blackstone";
                if (validNetherSurface && y + 2 <= 127 &&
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
        const std::uint8_t biome = biomeIdAt(localX, localZ);
        int typeId = pigmanId;
        bool ghast = false;
        bool piglin = false;

        if (biome == static_cast<std::uint8_t>(world::gen::NetherBiomeId::SoulSandValley)) {
            // Java Soul Sand Valley: skeleton 20, ghast 50, enderman 1.
            const unsigned int roll = random() % 71;
            ghast = roll >= 20 && roll < 70;
            if (roll < 20 && skeletonId >= 0) typeId = skeletonId;
            else if (ghast) typeId = ghastId;
            else if (endermanId >= 0) typeId = endermanId;
        } else if (biome == static_cast<std::uint8_t>(world::gen::NetherBiomeId::CrimsonForest)) {
            // Java Crimson Forest: zombified piglin 1, hoglin 9, piglin 5.
            const unsigned int roll = random() % 15;
            if (roll == 0) typeId = pigmanId;
            else if (roll < 10 && hoglinId >= 0) typeId = hoglinId;
            else if (piglinId >= 0) { typeId = piglinId; piglin = true; }
        } else if (biome == static_cast<std::uint8_t>(world::gen::NetherBiomeId::WarpedForest)) {
            // Java Warped Forest: endermen dominate the biome spawn table.
            if (endermanId >= 0) typeId = endermanId;
        } else if (biome == static_cast<std::uint8_t>(world::gen::NetherBiomeId::BasaltDeltas)) {
            // Java Basalt Deltas: ghast 40, magma cube 100.
            const unsigned int roll = random() % 140;
            ghast = roll < 40;
            if (ghast) typeId = ghastId;
            else if (magmaCubeId >= 0) typeId = magmaCubeId;
        } else {
            // Java Nether Wastes: ghast 50, zombified piglin 100, piglin 15.
            const unsigned int roll = random() % 165;
            ghast = roll < 50;
            piglin = roll >= 150;
            if (ghast) typeId = ghastId;
            else if (piglin) typeId = piglinId;
            else typeId = pigmanId;
        }
        // Ghasts hover above the terrain like Java's flying mobs; pigmen
        // stand on the surface. Cap below the bedrock roof (y>=128).
        const double spawnY = ghast
            ? std::min(static_cast<double>(surfaceY) + 1.0 + (random() % 8), 120.0)
            : static_cast<double>(surfaceY) + 1.0;
        PassiveAnimalSpawn spawn{
            entityId, typeId, worldX + 0.5, spawnY, worldZ + 0.5};
        if (piglin)
            spawn.variant = (random() & 1u) ? "crossbow" : "sword";
        spawns.push_back(std::move(spawn));
    }
    return spawns;
}

// Java's slime-chunk hash (ChunkGenerator.isSlimeChunk approximation).
bool isSlimeChunk(std::int64_t seed, int chunkX, int chunkZ) {
    long long i = static_cast<long long>(
        chunkX * chunkX * 4987142LL) ^ static_cast<long long>(
        chunkZ * chunkZ * 5947611LL) ^ seed;
    i = i * i * 13621LL ^ i * 12820163LL;
    return ((i >> 24) % 10) == 0;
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

bool PassiveAnimalEntity::applyMobEffect(::effect::Id id, int amplifier,
                                         int durationTicks) {
    return ::effect::apply(mobEffects_, id, amplifier, durationTicks);
}

bool PassiveAnimalEntity::removeMobEffect(::effect::Id id) {
    return ::effect::clear(mobEffects_, id);
}

bool PassiveAnimalEntity::clearMobEffects() {
    const bool had = !mobEffects_.empty();
    mobEffects_.clear();
    return had;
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
        id == "minecraft:arrow" ||
        id == "minecraft:trident") {
        // Projectile: FireballEntity/ArrowEntity::tickWithCollision
        // drives motion; no goals.
        return;
    }
    if (id == "minecraft:iron_golem") {
        // Java IronGolemEntity: hunts hostile mobs; otherwise wanders.
        goalSelector_.add(1, std::make_unique<ai::GolemGoal>(*this));
        // Java IronGolemLookGoal: face the golem's hostile target.
        goalSelector_.add(7, std::make_unique<ai::IronGolemLookGoal>(*this));
        goalSelector_.add(6, std::make_unique<ai::WanderAroundFarGoal>(*this, 1.0));
        goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 6.0f));
        goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
        return;
    }
    if (id == "minecraft:villager") {
        // Java VillagerEntity brain: work-seeking outranks wandering —
        // unemployed villagers walk to an unclaimed job site (POI) and
        // claim it. Zombie villagers never had professions.
        goalSelector_.add(2, std::make_unique<ai::AcquireJobSiteGoal>(*this));
        // Java OpenDoorsTask (priority-0 brain task): villagers swing
        // wooden doors open while pathing and close them behind.
        goalSelector_.add(3, std::make_unique<ai::DoorInteractGoal>(*this));
        // Java villager stroll behaviors: drift back toward the village
        // when far from a POI, wander near the job site otherwise.
        goalSelector_.add(4, std::make_unique<ai::GoToVillageGoal>(*this));
        goalSelector_.add(5, std::make_unique<ai::MoveThroughVillageGoal>(*this));
        goalSelector_.add(5, std::make_unique<ai::WanderAroundPointOfInterestGoal>(
            *this, 0.5, 200, 8.0));
    }
    // Java NeutralMob family: wolves, polar bears, pandas and dolphins
    // only fight back while provoked (recently hurt) — HostileMeleeGoal's
    // provokedOnly flag gates on fleeTime_. They don't run from damage
    // like prey mobs, so EscapeDangerGoal is skipped for them.
    if (id == "minecraft:wolf" || id == "minecraft:polar_bear" ||
        id == "minecraft:panda" || id == "minecraft:dolphin") {
        const double dmg = id == "minecraft:wolf" ? 4.0
            : id == "minecraft:polar_bear" ? 5.0
            : id == "minecraft:panda" ? 6.0 : 3.0;
        const double speed = id == "minecraft:dolphin" ? 0.4
            : id == "minecraft:panda" ? 0.22 : 0.3;
        const double reach = id == "minecraft:panda" ? 2.4 : 1.8;
        goalSelector_.add(2, std::make_unique<ai::HostileMeleeGoal>(
            *this, speed, static_cast<float>(dmg), reach, 20,
            -1, 0, 0, 12.0, true));
        if (id == "minecraft:dolphin") {
            // Java DolphinEntity: water goals — enter water when beached,
            // surface for air, jump/dive while hunting.
            goalSelector_.add(1, std::make_unique<ai::MoveIntoWaterGoal>(*this));
            goalSelector_.add(1, std::make_unique<ai::BreatheAirGoal>(*this));
            goalSelector_.add(3, std::make_unique<ai::DiveJumpingGoal>(*this));
            goalSelector_.add(4, std::make_unique<ai::DolphinJumpGoal>(*this));
            goalSelector_.add(1, std::make_unique<ai::SwimGoal>(*this));
        }
        goalSelector_.add(6, std::make_unique<ai::WanderAroundFarGoal>(*this, 0.8));
        goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 6.0f));
        goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
        return;
    }
    // Java SnowGolemEntity: same golem AI as the iron golem — hunts
    // hostile mobs, otherwise wanders.
    if (id == "minecraft:snow_golem") {
        goalSelector_.add(1, std::make_unique<ai::GolemGoal>(*this));
        goalSelector_.add(6, std::make_unique<ai::WanderAroundFarGoal>(*this, 1.0));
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
        // Java EntityAttributes.GENERIC_MOVEMENT_SPEED per mob
        // (createAttributes in each Entity class; inherited values shown
        // on the subclass). goalSteerSpeed() turns these plus the goal
        // nav speed into Java-equivalent terminal velocity.
        static const std::unordered_map<std::string, double> kMoveSpeed = {
            {"minecraft:zombie", 0.23}, {"minecraft:zombie_villager", 0.23},
            {"minecraft:husk", 0.23}, {"minecraft:drowned", 0.23},
            {"minecraft:skeleton", 0.25}, {"minecraft:stray", 0.25},
            {"minecraft:wither_skeleton", 0.25},
            {"minecraft:spider", 0.3}, {"minecraft:cave_spider", 0.3},
            {"minecraft:creeper", 0.25}, {"minecraft:witch", 0.25},
            {"minecraft:pillager", 0.35}, {"minecraft:vindicator", 0.35},
            {"minecraft:evoker", 0.5}, {"minecraft:illusioner", 0.5},
            {"minecraft:ravager", 0.3}, {"minecraft:guardian", 0.5},
            {"minecraft:blaze", 0.23},
            {"minecraft:piglin", 0.35}, {"minecraft:piglin_brute", 0.35},
        };
        if (const auto it = kMoveSpeed.find(mid); it != kMoveSpeed.end())
            setMovementSpeedAttribute(it->second);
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
        if (mid == "minecraft:drowned") {
            // Java DrownedEntity.method_7012: only naturally aggroes
            // players at night or while they touch water; a drowned
            // that was hurt still retaliates (RevengeGoal has no such
            // predicate — the gate is bypassed while provoked).
            goalSelector_.add(2, std::make_unique<ai::HostileMeleeGoal>(
                *this, 1.0, 3.0f, 1.9, 20, -1, 0, 0, 20.0, false,
                [](const ai::AiContext& ctx) {
                    // Missing hooks degrade to "always night / dry
                    // player" = unrestricted aggro (pre-gate behavior).
                    const bool night =
                        !ctx.isDaytime || !ctx.isDaytime();
                    const bool wet =
                        ctx.playerTouchingWater &&
                        ctx.playerTouchingWater();
                    return night || wet;
                }));
            // Java DrownedEntity.shouldBreakDoors() == false.
        } else if (mid == "minecraft:zombie" ||
                   mid == "minecraft:zombie_villager") {
            melee(1.0, 3.0f, 1.9, 20);
            // Java ZombieEntity BreakDoorGoal: undead smash wooden doors
            // blocking their path (mobGriefing-gated inside the goal).
            // Husk inherits this from ZombieEntity too.
            goalSelector_.add(2, std::make_unique<ai::BreakDoorGoal>(*this));
        } else if (mid == "minecraft:husk") {
            // Java HuskEntity: hunger effect on hit (30s); inherits
            // ZombieEntity's door breaking.
            melee(1.0, 3.0f, 1.9, 20, kHunger, 0, 600);
            goalSelector_.add(2, std::make_unique<ai::BreakDoorGoal>(*this));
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
        } else if (mid == "minecraft:piglin") {
            // Java PiglinBrain selects melee or crossbow combat from its
            // held weapon; gold armor suppresses natural player aggro.
            const auto targetable = [this](const ai::AiContext& ctx) {
                return piglinWeaponVariant() != "crossbow" &&
                    !isPiglinAdmiring() &&
                    !(ctx.playerWearingGoldArmor &&
                      ctx.playerWearingGoldArmor());
            };
            const auto crossbowTargetable = [this](const ai::AiContext& ctx) {
                return piglinWeaponVariant() == "crossbow" &&
                    !isPiglinAdmiring() &&
                    !(ctx.playerWearingGoldArmor &&
                      ctx.playerWearingGoldArmor());
            };
            goalSelector_.add(3,
                std::make_unique<ai::DoorInteractGoal>(*this));
            goalSelector_.add(2, std::make_unique<ai::HostileRangedGoal>(
                *this, 0.75, 40, -1, 0, 0, 5.0f, 10.0,
                crossbowTargetable));
            goalSelector_.add(2, std::make_unique<ai::HostileMeleeGoal>(
                *this, 1.0, 5.0f, 2.0, 20, -1, 0, 0, 16.0, false,
                targetable));
        } else if (mid == "minecraft:piglin_brute") {
            // Java PiglinBruteBrain: never barters or admires gold, is
            // always hostile to targetable players, and attacks at close
            // range with the golden axe. 7.5 is Java normal-difficulty
            // damage; 20-tick cooldown matches the melee attack cadence.
            goalSelector_.add(3,
                std::make_unique<ai::DoorInteractGoal>(*this));
            melee(1.0, 7.5f, 2.2, 20, -1, 0, 0, 16.0);
        } else if (mid == "minecraft:guardian") {
            // Java GuardianEntity: melee approximation of its laser
            // attack; spikes/beam rendering aren't modeled yet.
            melee(0.2, 4.0f, 2.0, 20, -1, 0, 0, 16.0);
        } else {
            // Unknown monster: generic melee fallback.
            melee(0.25, 3.0f, 1.9, 20);
        }
        // Java MobEntity water travel + undead daylight avoidance.
        // SwimGoal rides the JUMP control (slimes hop instead; flyers
        // don't swim) and is inserted after the per-type goals so
        // MobLeapGoal keeps JUMP on spiders when it is active.
        static const std::unordered_set<std::string> kNoSwim = {
            "minecraft:slime", "minecraft:magma_cube", "minecraft:phantom",
            "minecraft:vex", "minecraft:blaze",
        };
        if (kNoSwim.count(mid) == 0)
            goalSelector_.add(1, std::make_unique<ai::SwimGoal>(*this));
        // Java ZombieEntity/AbstractSkeletonEntity AvoidSunlightGoal /
        // EscapeSunlightGoal: the undead steer to shade while exposed —
        // weight 3 sits below melee (2) so they still fight, above
        // wander (6). Drowned are exempt like husks (no burn in sun).
        if (mid == "minecraft:zombie" || mid == "minecraft:husk" ||
            mid == "minecraft:zombie_villager" ||
            mid == "minecraft:skeleton" || mid == "minecraft:stray" ||
            mid == "minecraft:wither_skeleton")
            goalSelector_.add(3, std::make_unique<ai::AvoidSunlightGoal>(*this));
        // Java per-mob wander goals: hostile mobs mill around when they
        // have no target. Slimes hop via SlimeHopGoal, phantoms/vex swoop,
        // guardians/blazes have their own movement goals — exempt.
        if (mid == "minecraft:vindicator" || mid == "minecraft:evoker" ||
            mid == "minecraft:pillager" || mid == "minecraft:illusioner") {
            // Java IllagerEntity subclasses: WanderAroundGoal(0.6) @ 8.
            goalSelector_.add(8, std::make_unique<ai::WanderAroundGoal>(
                *this, 0.6));
        } else if (mid == "minecraft:ravager") {
            goalSelector_.add(5, std::make_unique<ai::WanderAroundFarGoal>(
                *this, 0.4));
        } else if (mid == "minecraft:witch") {
            goalSelector_.add(2, std::make_unique<ai::WanderAroundFarGoal>(
                *this, 1.0));
        } else if (mid == "minecraft:zombie" ||
                   mid == "minecraft:zombie_villager" ||
                   mid == "minecraft:husk" ||
                   mid == "minecraft:wither_skeleton" ||
                   mid == "minecraft:drowned") {
            // ZombieEntity family: WanderAroundFarGoal(1.0) @ 7.
            goalSelector_.add(7, std::make_unique<ai::WanderAroundFarGoal>(
                *this, 1.0));
        } else if (mid == "minecraft:skeleton" || mid == "minecraft:stray" ||
                   mid == "minecraft:spider" || mid == "minecraft:cave_spider" ||
                   mid == "minecraft:creeper") {
            // AbstractSkeleton/Spider/CreeperEntity: @ 5 (creeper/spider
            // use 0.8 speed).
            goalSelector_.add(5, std::make_unique<ai::WanderAroundFarGoal>(
                *this, mid == "minecraft:creeper" ||
                           mid == "minecraft:spider" ||
                           mid == "minecraft:cave_spider" ? 0.8 : 1.0));
        } else if (mid != "minecraft:slime" && mid != "minecraft:magma_cube" &&
                   mid != "minecraft:phantom" && mid != "minecraft:vex" &&
                   mid != "minecraft:guardian" && mid != "minecraft:blaze") {
            // Unknown monster fallback: generic far wander like zombies.
            goalSelector_.add(7, std::make_unique<ai::WanderAroundFarGoal>(
                *this, 1.0));
        }
        lookGoals();
        return;
    }
    // Java AnimalEntity goals for every remaining passive type: TemptGoal
    // for breedable stock (food identifiers mirror each mob's breeding
    // items) and SwimGoal on the JUMP control so mobs don't sink.
    if (id == "minecraft:cow" || id == "minecraft:sheep" ||
        id == "minecraft:mooshroom") {
        goalSelector_.add(3, std::make_unique<ai::TemptGoal>(
            *this, 1.25,
            std::unordered_set<std::string>{"minecraft:wheat"}));
    } else if (id == "minecraft:pig") {
        goalSelector_.add(3, std::make_unique<ai::TemptGoal>(
            *this, 1.25,
            std::unordered_set<std::string>{"minecraft:carrot",
                "minecraft:potato", "minecraft:beetroot"}));
    } else if (id == "minecraft:chicken") {
        // Java ChickenEntity: seeds tempt.
        goalSelector_.add(3, std::make_unique<ai::TemptGoal>(
            *this, 1.25,
            std::unordered_set<std::string>{"minecraft:wheat_seeds"}));
    } else if (id == "minecraft:rabbit") {
        // Java RabbitEntity: carrots tempt.
        goalSelector_.add(3, std::make_unique<ai::TemptGoal>(
            *this, 1.25,
            std::unordered_set<std::string>{"minecraft:carrot"}));
    } else if (id == "minecraft:horse" || id == "minecraft:donkey" ||
               id == "minecraft:mule" || id == "minecraft:llama" ||
               id == "minecraft:trader_llama") {
        // Java AbstractHorseEntity.isBreedingItem.
        goalSelector_.add(3, std::make_unique<ai::TemptGoal>(
            *this, 1.25,
            std::unordered_set<std::string>{"minecraft:wheat",
                "minecraft:sugar", "minecraft:golden_carrot",
                "minecraft:apple", "minecraft:golden_apple"}));
    }
    // Bats fly — no swim goal; every other passive swims.
    if (id != "minecraft:bat")
        goalSelector_.add(1, std::make_unique<ai::SwimGoal>(*this));
    goalSelector_.add(1, std::make_unique<ai::EscapeDangerGoal>(*this, 1.25));
    if (getKind() == PassiveAnimalKind::SHEEP) {
        goalSelector_.add(5, std::make_unique<ai::EatGrassGoal>(*this));
    }
    // Java SchoolingFishEntity/SwimAroundGoal: fish wander only through
    // water blocks — they never path onto land.
    static const std::unordered_set<std::string> kFish = {
        "minecraft:cod", "minecraft:salmon", "minecraft:pufferfish",
        "minecraft:tropical_fish", "minecraft:squid",
    };
    if (kFish.count(id)) {
        goalSelector_.add(6, std::make_unique<ai::SwimAroundGoal>(*this, 1.0));
    } else {
        goalSelector_.add(6, std::make_unique<ai::WanderAroundFarGoal>(*this, 1.0));
    }
    goalSelector_.add(7, std::make_unique<ai::LookAtEntityGoal>(*this, 6.0f));
    goalSelector_.add(8, std::make_unique<ai::LookAroundGoal>(*this));
}

void PassiveAnimalEntity::tick() {
    tickWithCollision([this](const Math::Box& box) {
        return box.y1 < groundY_ - 1.0e-7;
    });
}

void PassiveAnimalEntity::tickAi(const ai::AiContext& context) {
    const auto* type = getType();
    if (type && type->identifier == "minecraft:piglin") {
        if (isPiglinAdmiring()) {
            setSteerVelocity(-getVelocityX() * 0.6,
                             -getVelocityZ() * 0.6);
            if (context.completePiglinBarter) {
                if (piglinAdmireTicks_ <= 0) piglinAdmireTicks_ = 120;
                if (--piglinAdmireTicks_ <= 0) {
                    context.completePiglinBarter(
                        getId(), getDimension(), getX(), getY(), getZ());
                    stopPiglinAdmiring();
                    if (context.syncEntityVariant)
                        context.syncEntityVariant(getId(), getVariant());
                }
            }
            return;
        }
        if (isPiglinCelebrating()) {
            setSteerVelocity(-getVelocityX() * 0.6,
                             -getVelocityZ() * 0.6);
            if (context.syncEntityVariant && piglinCelebrateTicks_ > 0 &&
                --piglinCelebrateTicks_ == 0) {
                stopPiglinCelebrating();
                context.syncEntityVariant(getId(), getVariant());
            }
            return;
        }

        if (context.nearestZombifiedPiglin) {
            const auto threat = context.nearestZombifiedPiglin(
                getDimension(), getX(), getY(), getZ(), 6.0);
            if (threat) {
                const double dx = getX() - threat->position.x;
                const double dz = getZ() - threat->position.z;
                const double distance = std::sqrt(dx * dx + dz * dz);
                if (distance > 1.0e-3) {
                    const double speed = goalSteerSpeed(1.0, 1.0);
                    setSteerVelocity(dx / distance * speed,
                                     dz / distance * speed);
                    setRotation(static_cast<float>(
                        std::atan2(-dx, dz) * 180.0 / M_PI), getPitch());
                    return;
                }
            }
        }

        if (context.nearestPiglinRepellent) {
            const auto repellent = context.nearestPiglinRepellent(
                getX(), getY(), getZ(), 8.0);
            if (repellent) {
                const double dx = getX() - repellent->x;
                const double dz = getZ() - repellent->z;
                const double distance = std::sqrt(dx * dx + dz * dz);
                if (distance > 1.0e-3) {
                    const double speed = goalSteerSpeed(1.0, 1.0);
                    setSteerVelocity(dx / distance * speed,
                                     dz / distance * speed);
                    setRotation(static_cast<float>(
                        std::atan2(-dx, dz) * 180.0 / M_PI), getPitch());
                    return;
                }
            }
        }

        if (context.nearestPiglinGold && context.pickupPiglinGold) {
            const auto target = context.nearestPiglinGold(
                getDimension(), getX(), getY(), getZ(), 9.0);
            if (target && (!context.hasLineOfSight ||
                context.hasLineOfSight(
                    Math::Vec3d(getX(), getY() + 1.5, getZ()),
                    Math::Vec3d(target->x, target->y, target->z)))) {
                const double dx = target->x - getX();
                const double dy = target->y - getY();
                const double dz = target->z - getZ();
                const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (distance <= 1.0) {
                    setSteerVelocity(-getVelocityX() * 0.6,
                                     -getVelocityZ() * 0.6);
                    if (context.pickupPiglinGold(getDimension(),
                                                  target->entityId)) {
                        startPiglinAdmiring();
                        if (context.syncEntityVariant)
                            context.syncEntityVariant(getId(), getVariant());
                    }
                } else if (distance > 1.0e-3) {
                    const float desiredYaw = static_cast<float>(
                        std::atan2(-dx, dz) * 180.0 / M_PI);
                    setRotation(desiredYaw, getPitch());
                    const double speed = goalSteerSpeed(1.0, 1.0);
                    setSteerVelocity(dx / distance * speed,
                                     dz / distance * speed);
                    if (dy > 1.0 && isOnGround()) requestJump();
                }
                return;
            }
        }

        // Java PiglinBrain follows a nearby player holding gold while idle.
        if (context.nearestPlayer && context.playerHeldItems) {
            const auto player = context.nearestPlayer();
            const auto held = context.playerHeldItems();
            if (player && held &&
                ((*held)[0] == "minecraft:gold_ingot" ||
                 (*held)[1] == "minecraft:gold_ingot")) {
                const double dx = player->x - getX();
                const double dy = player->y - getY();
                const double dz = player->z - getZ();
                const double distance = std::sqrt(dx * dx + dy * dy + dz * dz);
                if (distance > 3.5 && distance <= 14.0) {
                    const float desiredYaw = static_cast<float>(
                        std::atan2(-dx, dz) * 180.0 / M_PI);
                    setRotation(desiredYaw, getPitch());
                    const double speed = goalSteerSpeed(0.8, 1.0);
                    setSteerVelocity(dx / distance * speed,
                                     dz / distance * speed);
                    if (dy > 1.0 && isOnGround()) requestJump();
                    return;
                }
            }
        }

        if (context.nearestPiglinHoglin && context.damageEntity) {
            if (piglinHuntCooldownTicks_ > 0) --piglinHuntCooldownTicks_;
            if (piglinHuntAttackCooldownTicks_ > 0)
                --piglinHuntAttackCooldownTicks_;
            if (piglinHuntCooldownTicks_ == 0) {
                const auto hoglin = context.nearestPiglinHoglin(
                    getDimension(), getX(), getY(), getZ(), 12.0);
                if (hoglin && (!context.hasLineOfSight ||
                    context.hasLineOfSight(
                        Math::Vec3d(getX(), getY() + 1.4, getZ()),
                        Math::Vec3d(hoglin->position.x,
                                    hoglin->position.y + 0.7,
                                    hoglin->position.z)))) {
                    const double dx = hoglin->position.x - getX();
                    const double dy = hoglin->position.y - getY();
                    const double dz = hoglin->position.z - getZ();
                    const double distance = std::sqrt(
                        dx * dx + dy * dy + dz * dz);
                    if (distance > 2.2) {
                        const float desiredYaw = static_cast<float>(
                            std::atan2(-dx, dz) * 180.0 / M_PI);
                        setRotation(desiredYaw, getPitch());
                        const double speed = goalSteerSpeed(1.0, 1.0);
                        setSteerVelocity(dx / distance * speed,
                                         dz / distance * speed);
                    } else if (piglinHuntAttackCooldownTicks_ == 0) {
                        context.damageEntity(hoglin->entityId, 5.0f);
                        piglinHuntAttackCooldownTicks_ = 40;
                        if (hoglin->health <= 5.0f) {
                            piglinHuntCooldownTicks_ = 600 + nextInt(1800);
                            startPiglinCelebrating();
                            if (context.syncEntityVariant)
                                context.syncEntityVariant(getId(),
                                                          getVariant());
                        }
                    }
                    return;
                }
            }
        }
    }
    goalSelector_.tick(context);
}

void PassiveAnimalEntity::setVariant(const std::string& variant) {
    variant_ = variant;
    const auto* type = getType();
    if (type && type->identifier == "minecraft:piglin") {
        piglinAdmireTicks_ = isPiglinAdmiring() ? 120 : 0;
        piglinCelebrateTicks_ = isPiglinCelebrating() ? 200 : 0;
    }
}

std::string PassiveAnimalEntity::piglinWeaponVariant() const {
    const std::size_t separator = variant_.find('|');
    return separator == std::string::npos
        ? variant_ : variant_.substr(0, separator);
}

bool PassiveAnimalEntity::isPiglinAdmiring() const {
    return variant_.find("|admiring") != std::string::npos;
}

bool PassiveAnimalEntity::isPiglinCelebrating() const {
    return variant_.find("|celebrating") != std::string::npos;
}

void PassiveAnimalEntity::startPiglinAdmiring() {
    std::string weapon = piglinWeaponVariant();
    if (weapon != "crossbow") weapon = "sword";
    variant_ = weapon + "|admiring";
    piglinAdmireTicks_ = 120;
}

void PassiveAnimalEntity::stopPiglinAdmiring() {
    variant_ = piglinWeaponVariant();
    piglinAdmireTicks_ = 0;
}

void PassiveAnimalEntity::startPiglinCelebrating() {
    std::string weapon = piglinWeaponVariant();
    if (weapon != "crossbow") weapon = "sword";
    variant_ = weapon + "|celebrating";
    piglinCelebrateTicks_ = 200;
}

void PassiveAnimalEntity::stopPiglinCelebrating() {
    variant_ = piglinWeaponVariant();
    piglinCelebrateTicks_ = 0;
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
    swimSteerY_ = 0.0;
    jumpRequested_ = false;
    const double pendingJumpPower = jumpPower_;
    jumpPower_ = -1.0;
    tickAi(context);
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
        // when idle so mobs don't hover. swimSteerY_ is the SwimGoal
        // channel (JUMP control) — additive so MOVE goals can steer
        // horizontally at the same time.
        velocityY_ = (steerY_ + swimSteerY_) * 1.5 + velocityY_ * 0.8 - 0.015;
        if (std::abs(velocityY_) < 0.02) velocityY_ = -0.02;
    }

    // Java Entity.isAffectedByDaylight: undead mobs burn in the sun.
    // The hook already gates on dimension + daytime + sky exposure.
    if (!inWater_ && context.exposedToDaylight) {
        // Java burnsInDaylight/isInDaylight: zombie family (husk and
        // drowned are the exceptions — burnsInDaylight() == false),
        // skeleton family incl. wither skeleton, and phantoms all
        // ignite in sunlight.
        static const std::unordered_set<std::string> kBurnTypes = {
            "minecraft:zombie", "minecraft:zombie_villager",
            "minecraft:skeleton", "minecraft:stray",
            "minecraft:wither_skeleton",
            "minecraft:phantom",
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

void PassiveAnimalEntity::tickAge() {
    // Java EnderCrystalEntity.field_7034: random 0..99999 phase so
    // crystals don't all spin in sync, then +1 per entity tick.
    if (ageTicks_ < 0) ageTicks_ = static_cast<int>(random_() % 100000);
    ++ageTicks_;
    lastAgeTick_ = std::chrono::steady_clock::now();
}

float PassiveAnimalEntity::getAgeTicks() const {
    if (ageTicks_ < 0) return 0.0f;
    // Fraction toward the next tick for smooth rendering; clamped so a
    // paused game (tickAge stops being called) holds the spin still.
    const double frac = std::chrono::duration<double>(
        std::chrono::steady_clock::now() - lastAgeTick_).count() / 0.05;
    return static_cast<float>(ageTicks_ + std::clamp(frac, 0.0, 1.0));
}

float PassiveAnimalEntity::swellForRender() {
    // Frame-rate-independent-ish ease toward the last server-reported
    // fuse progress (position packets arrive once per server tick).
    swellDisplay_ += (swellProgress_ - swellDisplay_) * 0.35f;
    return swellDisplay_;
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
