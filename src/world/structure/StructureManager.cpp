#include "world/structure/StructureManager.h"
#include "world/structure/Structure.h"
#include "world/structure/pool/StructurePoolBasedGenerator.h"
#include "world/structure/BuriedTreasureGenerator.h"
#include "world/structure/DesertTempleGenerator.h"
#include "world/structure/JungleTempleGenerator.h"
#include "world/structure/SwampHutGenerator.h"
#include "world/structure/VillageGenerator.h"
#include "world/structure/IglooGenerator.h"
#include "world/structure/ShipwreckGenerator.h"
#include "world/structure/FossilGenerator.h"
#include "world/structure/UnderwaterRuinGenerator.h"
#include "world/structure/PillagerOutpostGenerator.h"
#include "world/structure/MineshaftGenerator.h"
#include "world/structure/StrongholdGenerator.h"
#include "world/structure/WoodlandMansionGenerator.h"
#include "world/structure/NetherFortressGenerator.h"
#include "world/structure/BastionRemnantGenerator.h"
#include "world/structure/RuinedPortalGenerator.h"
#include "world/structure/OceanMonumentGenerator.h"
#include "world/structure/StructureFeature.h"
#include "world/ChunkSerializer.h"
#include "world/gen/ChunkRandom.h"
#include "world/gen/NetherBiomeRegistry.h"
#include "nbt/NbtIo.h"

#include <algorithm>
#include <cmath>
#include <cctype>
#include <limits>
#include <filesystem>

namespace world::structure {

StructureManager::StructureManager()
    : poolRegistry(&pool::StructurePoolBasedGenerator::REGISTRY),
      structureBasePath("data/minecraft/structures") {}

StructureManager::StructureManager(const std::filesystem::path& structureBasePath)
    : poolRegistry(&pool::StructurePoolBasedGenerator::REGISTRY),
      structureBasePath(structureBasePath) {}

void StructureManager::generateStructures(StructureContext& context) {
    BuriedTreasureGenerator::generate(context);
    DesertTempleGenerator::generate(context);
    SwampHutGenerator::generate(context);
    JungleTempleGenerator::generate(context);
    VillageGenerator::generate(context);
    IglooGenerator::generate(context);
    ShipwreckGenerator::generate(context);
    FossilGenerator::generate(context);
    UnderwaterRuinGenerator::generate(context);
    OceanMonumentGenerator::generate(context);
    PillagerOutpostGenerator::generate(context);
    MineshaftGenerator::generate(context);
    StrongholdGenerator::generate(context);
    WoodlandMansionGenerator::generate(context);
    RuinedPortalGenerator::generate(context);
}

std::shared_ptr<Structure> StructureManager::getStructureOrBlank(const std::string& id) {
    auto structure = getStructure(id);
    if (structure) return structure;
    
    // Return blank structure if not found
    return std::make_shared<Structure>();
}

std::shared_ptr<Structure> StructureManager::getStructure(const std::string& id) {
    // Check cache first
    auto it = structures.find(id);
    if (it != structures.end()) {
        return it->second;
    }
    
    // Load from file
    std::filesystem::path structurePath = structureBasePath / (id + ".nbt");
    if (!std::filesystem::exists(structurePath)) {
        // Try with minecraft: prefix
        std::string idStr = id;
        if (idStr.rfind("minecraft:", 0) == 0) {
            idStr = idStr.substr(10);
        }
        structurePath = structureBasePath / (idStr + ".nbt");
    }
    
    if (!std::filesystem::exists(structurePath)) {
        return nullptr;
    }
    
    auto nbt = nbt::NbtIo::readCompressed(structurePath);
    if (!nbt) {
        return nullptr;
    }
    
    auto structure = Structure::read(nbt);
    if (structure) {
        structures[id] = structure;
    }
    
    return structure;
}

void StructureManager::unloadStructure(const std::string& id) {
    structures.erase(id);
}

namespace {
std::string canonicalName(std::string name) {
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    if (name.rfind("minecraft:", 0) == 0) name.erase(0, 10);
    if (name == "desert_pyramid") return "desert_pyramid";
    if (name == "jungle_pyramid" || name == "jungle_temple") return "jungle_pyramid";
    if (name == "swamp_hut") return "swamp_hut";
    if (name == "buried_treasure") return "buried_treasure";
    if (name == "mineshaft") return "mineshaft";
    if (name == "pillager_outpost") return "pillager_outpost";
    if (name == "fortress") return "fortress";
    if (name == "bastion_remnant" || name == "bastion") return "bastion_remnant";
    if (name == "stronghold") return "stronghold";
    if (name == "ocean_ruin") return "ocean_ruin";
    if (name == "igloo") return "igloo";
    if (name == "monument") return "monument";
    if (name == "end_city" || name == "endcity") return "end_city";
    if (name == "mansion") return "mansion";
    if (name == "shipwreck") return "shipwreck";
    if (name == "village") return "village";
    if (name == "ruined_portal") return "ruined_portal";
    if (name == "nether_fossil") return "nether_fossil";
    return {};
}

bool hasValidBiome(const std::string& name, const std::string& biome) {
    if (name == "desert_pyramid") {
        return biome == "desert" || biome == "desert_hills" || biome == "desert_lakes";
    }
    if (name == "jungle_pyramid") {
        return biome == "jungle" || biome == "jungle_hills" || biome == "jungle_edge" ||
               biome == "modified_jungle" || biome == "modified_jungle_edge" ||
               biome == "bamboo_jungle" || biome == "bamboo_jungle_hills";
    }
    if (name == "swamp_hut") return biome == "swamp" || biome == "swamp_hills";
    if (name == "buried_treasure") {
        return biome == "beach" || biome == "snowy_beach";
    }
    if (name == "mineshaft") return true;
    if (name == "pillager_outpost") {
        return biome == "plains" || biome == "desert" || biome == "savanna" ||
               biome == "taiga" || biome == "snowy_tundra" || biome == "snowy_taiga";
    }
    if (name == "fortress") return true;
    if (name == "bastion_remnant") return true;
    if (name == "stronghold") return true;
    if (name == "ocean_ruin") {
        return biome == "ocean" || biome == "deep_ocean" || biome == "cold_ocean" ||
               biome == "deep_cold_ocean" || biome == "warm_ocean" || biome == "deep_warm_ocean" ||
               biome == "lukewarm_ocean" || biome == "deep_lukewarm_ocean" ||
               biome == "frozen_ocean" || biome == "deep_frozen_ocean";
    }
    if (name == "igloo") {
        return biome == "snowy_tundra" || biome == "snowy_taiga" || biome == "snowy_mountains";
    }
    if (name == "monument") {
        return biome == "ocean" || biome == "deep_ocean" || biome == "cold_ocean" ||
               biome == "deep_cold_ocean" || biome == "frozen_ocean" || biome == "deep_frozen_ocean";
    }
    if (name == "end_city") return true;
    if (name == "mansion") {
        return biome == "dark_forest" || biome == "dark_forest_hills";
    }
    if (name == "shipwreck") {
        // Java: ocean biomes + beach/snowy_beach (beached variant). No
        // stone_shore — StoneShoreBiome has no SHIPWRECK feature.
        return biome == "ocean" || biome == "deep_ocean" || biome == "cold_ocean" ||
               biome == "deep_cold_ocean" || biome == "warm_ocean" || biome == "deep_warm_ocean" ||
               biome == "lukewarm_ocean" || biome == "deep_lukewarm_ocean" ||
               biome == "frozen_ocean" || biome == "deep_frozen_ocean" ||
               biome == "beach" || biome == "snowy_beach";
    }
    if (name == "village") {
        return biome == "plains" || biome == "sunflower_plains" || biome == "desert" ||
               biome == "savanna" || biome == "savanna_plateau" ||
               biome == "shattered_savanna" || biome == "shattered_savanna_plateau" ||
               biome == "taiga" || biome == "taiga_hills" || biome == "taiga_mountains" ||
               biome == "giant_tree_taiga" || biome == "giant_tree_taiga_hills" ||
               biome == "giant_spruce_taiga" || biome == "giant_spruce_taiga_hills" ||
               biome == "snowy_tundra" || biome == "snowy_taiga" || biome == "snowy_taiga_hills";
    }
    if (name == "ruined_portal") {
        // Every overworld biome has a ruined portal type in Java; only
        // the End/Nether/the_void lack it.
        return biome != "nether" && biome != "the_end" && biome != "the_void" &&
               biome.find("end_") != 0 && biome != "small_end_islands";
    }
    return false;
}

std::pair<int, int> startFor(const std::string& name, std::int64_t seed, int chunkX, int chunkZ) {
    if (name == "buried_treasure") return {chunkX, chunkZ};
    if (name == "mineshaft") return StructureFeature::getSpacedStartChunk(seed, chunkX, chunkZ, 1, 0, 0);
    if (name == "pillager_outpost") return StructureFeature::getSpacedStartChunk(seed, chunkX, chunkZ, 32, 8, 165745296);
    if (name == "fortress")
        return NetherFortressGenerator::isFortressStartChunk(seed, chunkX, chunkZ)
            ? std::pair<int, int>{chunkX, chunkZ}
            : std::pair<int, int>{std::numeric_limits<int>::min(),
                                  std::numeric_limits<int>::min()};
    if (name == "bastion_remnant")
        return BastionRemnantGenerator::isStartChunk(seed, chunkX, chunkZ)
            ? std::pair<int, int>{chunkX, chunkZ}
            : std::pair<int, int>{std::numeric_limits<int>::min(),
                                  std::numeric_limits<int>::min()};
    if (name == "stronghold")
        return StrongholdGenerator::isStartChunk(seed, chunkX, chunkZ)
            ? std::pair<int, int>{chunkX, chunkZ}
            : std::pair<int, int>{std::numeric_limits<int>::min(),
                                  std::numeric_limits<int>::min()};
    if (name == "ocean_ruin") return StructureFeature::getSpacedStartChunk(seed, chunkX, chunkZ, 20, 8, 14357621);
    if (name == "igloo") return StructureFeature::getSpacedStartChunk(seed, chunkX, chunkZ, 32, 8, 14357618);
    if (name == "monument") return StructureFeature::getSpacedStartChunk(seed, chunkX, chunkZ, 32, 5, 10387313);
    if (name == "end_city")
        return StructureFeature::getSpacedStartChunk(seed, chunkX, chunkZ,
                                                     20, 11, 10387313,
                                                     /*averagePairs*/ true);
    if (name == "mansion")
        return StructureFeature::getSpacedStartChunk(seed, chunkX, chunkZ,
                                                     80, 20, 10387319,
                                                     /*averagePairs*/ true);
    if (name == "shipwreck") return StructureFeature::getSpacedStartChunk(seed, chunkX, chunkZ, 24, 4, 165745295);
    if (name == "village") return StructureFeature::getSpacedStartChunk(seed, chunkX, chunkZ, 32, 8, 10387312);
    if (name == "ruined_portal") return StructureFeature::getSpacedStartChunk(seed, chunkX, chunkZ, 40, 15, 34222645);
    if (name == "nether_fossil") return StructureFeature::getSpacedStartChunk(seed, chunkX, chunkZ, 2, 1, 14357921);
    const int modifier = name == "desert_pyramid" ? 14357617 :
                         name == "jungle_pyramid" ? 14357619 : 14357620;
    return StructureFeature::getSpacedStartChunk(seed, chunkX, chunkZ, 32, 8, modifier);
}

bool passesStartChance(const std::string& name, std::int64_t seed, int chunkX, int chunkZ) {
    if (name == "buried_treasure") {
        gen::ChunkRandom random;
        random.setStructureSeed(seed, chunkX, chunkZ, 10387320);
        return random.nextFloat() < 0.01f;
    }
    if (name == "mineshaft") {
        gen::ChunkRandom random;
        random.setStructureSeed(seed, chunkX, chunkZ, 0);
        return random.nextFloat() < 0.004f;
    }
    if (name == "pillager_outpost") {
        gen::ChunkRandom random;
        random.setStructureSeed(seed, chunkX, chunkZ, 165745296);
        return random.nextFloat() < 0.05f;
    }
    if (name == "ocean_ruin") {
        gen::ChunkRandom random;
        random.setStructureSeed(seed, chunkX, chunkZ, 14357921);
        return random.nextFloat() < 0.02f;
    }
    // Shipwreck has no start-chance roll in Java (AbstractTempleFeature
    // only checks the grid position + biome) — fall through to `return true`.
    if (name == "igloo") {
        gen::ChunkRandom random;
        random.setStructureSeed(seed, chunkX, chunkZ, 14357618);
        return random.nextFloat() < 0.05f;
    }
    return true;
}

} // namespace

std::optional<LocatedStructure> StructureManager::locateStructure(const std::string& requestedName,
                                                                  std::int64_t worldSeed,
                                                                  int originX, int originZ,
                                                                  int radiusChunks,
                                                                  const BiomeLookup& biomeAt) {
    const std::string name = canonicalName(requestedName);
    if (name.empty() || radiusChunks < 0) return std::nullopt;
    const int centerChunkX = StructureFeature::floorDiv(originX, 16);
    const int centerChunkZ = StructureFeature::floorDiv(originZ, 16);
    const int maxChunkX = centerChunkX + radiusChunks;
    const int maxChunkZ = centerChunkZ + radiusChunks;
    std::optional<LocatedStructure> nearest;
    std::int64_t nearestDistanceSquared = std::numeric_limits<std::int64_t>::max();

    for (int ring = 0; ring <= radiusChunks; ++ring) {
        for (int offsetX = -ring; offsetX <= ring; ++offsetX) {
            for (int offsetZ = -ring; offsetZ <= ring; ++offsetZ) {
                if (std::max(std::abs(offsetX), std::abs(offsetZ)) != ring) continue;
                const int chunkX = centerChunkX + offsetX;
                const int chunkZ = centerChunkZ + offsetZ;
                const auto [startX, startZ] = startFor(name, worldSeed, chunkX, chunkZ);
                if (startX != chunkX || startZ != chunkZ ||
                    !passesStartChance(name, worldSeed, chunkX, chunkZ)) continue;
                // Sample the same column generation checks (startWorld + 8).
                if (name == "end_city") {
                    // End cities gate on the End biome field + terrain
                    // height, not the overworld biome lookup — ask the
                    // generator itself so /locate never reports starts
                    // that generation would reject.
                    if (!world::ChunkSerializer::endCityStartChunkValid(
                            worldSeed, chunkX, chunkZ)) continue;
                } else if (name == "nether_fossil") {
                    // Nether fossils only generate in soul sand valley;
                    // the overworld biomeAt lookup can't see nether
                    // biomes, so check the nether biome field directly.
                    if (gen::netherBiomeIdForCoordinates(
                            worldSeed, chunkX * 16 + 8, chunkZ * 16 + 8)
                        != gen::NetherBiomeId::SoulSandValley) continue;
                } else if (!hasValidBiome(name, biomeAt(chunkX * 16 + 8, chunkZ * 16 + 8).name)) continue;
                // Mansions additionally reject starts whose corner terrain
                // dips below y=60 during generation — mirror that here so
                // /locate never reports a mansion that won't spawn.
                if (name == "mansion" &&
                    !WoodlandMansionGenerator::startHeightValid(
                        worldSeed, chunkX * 16, chunkZ * 16)) continue;

                const std::int64_t distanceSquared =
                    static_cast<std::int64_t>(offsetX) * offsetX + static_cast<std::int64_t>(offsetZ) * offsetZ;
                if (distanceSquared >= nearestDistanceSquared) continue;
                nearestDistanceSquared = distanceSquared;
                // StrongholdGenerator centres the complex 48 blocks into
                // its start chunk — report that so /locate lands on it.
                const int positionOffset =
                    name == "buried_treasure" ? 9 :
                    name == "stronghold" ? 48 :
                    name == "fortress" ? 64 : 0;
                nearest = LocatedStructure{name, chunkX * 16 + positionOffset,
                                           chunkZ * 16 + positionOffset,
                                           static_cast<int>(std::sqrt(static_cast<double>(distanceSquared) * 256.0))};
            }
        }
        if (nearest) break;
    }
    return nearest;
}

} // namespace world::structure
