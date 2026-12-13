#include "world/gen/BiomeRegistry.h"

#include <algorithm>
#include <array>

namespace world::gen {
namespace {

const std::vector<BiomeDefinition> BIOMES = {
    {0, "ocean", 0.5f, 0.5f, -1.0f, 0.1f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {1, "plains", 0.8f, 0.4f, 0.125f, 0.05f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {2, "desert", 2.0f, 0.0f, 0.125f, 0.05f, block::BlockId::SAND, block::BlockId::SAND, block::BlockId::GRAVEL},
    {3, "mountains", 0.2f, 0.3f, 1.0f, 0.5f, block::BlockId::STONE, block::BlockId::STONE, block::BlockId::GRAVEL},
    {4, "forest", 0.7f, 0.8f, 0.1f, 0.2f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {5, "taiga", 0.25f, 0.8f, 0.2f, 0.2f, block::BlockId::PODZOL, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {6, "swamp", 0.8f, 0.9f, -0.2f, 0.1f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {7, "river", 0.5f, 0.5f, -0.5f, 0.0f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {8, "nether", 2.0f, 0.0f, 0.1f, 0.2f, block::BlockId::STONE, block::BlockId::STONE, block::BlockId::STONE},
    {9, "the_end", 0.5f, 0.5f, 0.1f, 0.2f, block::BlockId::END_STONE, block::BlockId::END_STONE, block::BlockId::END_STONE},
    {10, "frozen_ocean", 0.0f, 0.5f, -1.0f, 0.1f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {11, "frozen_river", 0.0f, 0.5f, -0.5f, 0.0f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {12, "snowy_tundra", 0.0f, 0.5f, 0.125f, 0.05f, block::BlockId::SNOW_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {13, "snowy_mountains", 0.0f, 0.5f, 0.45f, 0.3f, block::BlockId::SNOW_BLOCK, block::BlockId::STONE, block::BlockId::GRAVEL},
    {14, "mushroom_fields", 0.9f, 1.0f, 0.2f, 0.3f, block::BlockId::MYCELIUM, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {15, "mushroom_field_shore", 0.9f, 1.0f, 0.0f, 0.025f, block::BlockId::MYCELIUM, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {16, "beach", 0.8f, 0.4f, 0.0f, 0.025f, block::BlockId::SAND, block::BlockId::SAND, block::BlockId::GRAVEL},
    {17, "desert_hills", 2.0f, 0.0f, 0.45f, 0.3f, block::BlockId::SAND, block::BlockId::SAND, block::BlockId::GRAVEL},
    {18, "wooded_hills", 0.7f, 0.8f, 0.45f, 0.3f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {19, "taiga_hills", 0.25f, 0.8f, 0.45f, 0.3f, block::BlockId::PODZOL, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {20, "mountain_edge", 0.2f, 0.3f, 0.8f, 0.3f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {21, "jungle", 0.95f, 0.9f, 0.1f, 0.2f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {22, "jungle_hills", 0.95f, 0.9f, 0.45f, 0.3f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {23, "jungle_edge", 0.95f, 0.8f, 0.1f, 0.2f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {24, "deep_ocean", 0.5f, 0.5f, -1.8f, 0.1f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {25, "stone_shore", 0.2f, 0.3f, 0.1f, 0.8f, block::BlockId::STONE, block::BlockId::STONE, block::BlockId::GRAVEL},
    {26, "snowy_beach", 0.05f, 0.3f, 0.0f, 0.025f, block::BlockId::SAND, block::BlockId::SAND, block::BlockId::GRAVEL},
    {27, "birch_forest", 0.6f, 0.6f, 0.1f, 0.2f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {28, "birch_forest_hills", 0.6f, 0.6f, 0.45f, 0.3f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {29, "dark_forest", 0.7f, 0.8f, 0.1f, 0.2f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {30, "snowy_taiga", -0.5f, 0.4f, 0.2f, 0.2f, block::BlockId::SNOW_BLOCK, block::BlockId::PODZOL, block::BlockId::ICE},
    {31, "snowy_taiga_hills", -0.5f, 0.4f, 0.45f, 0.3f, block::BlockId::SNOW_BLOCK, block::BlockId::PODZOL, block::BlockId::ICE},
    {32, "giant_tree_taiga", 0.3f, 0.8f, 0.2f, 0.2f, block::BlockId::PODZOL, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {33, "giant_tree_taiga_hills", 0.3f, 0.8f, 0.45f, 0.3f, block::BlockId::PODZOL, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {34, "wooded_mountains", 0.2f, 0.3f, 1.0f, 0.5f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {35, "savanna", 1.2f, 0.0f, 0.125f, 0.05f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {36, "savanna_plateau", 1.0f, 0.0f, 1.5f, 0.025f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {37, "badlands", 2.0f, 0.0f, 0.1f, 0.2f, block::BlockId::RED_SAND, block::BlockId::WHITE_TERRACOTTA, block::BlockId::GRAVEL},
    {38, "wooded_badlands_plateau", 2.0f, 0.0f, 1.5f, 0.025f, block::BlockId::RED_SAND, block::BlockId::WHITE_TERRACOTTA, block::BlockId::GRAVEL},
    {39, "badlands_plateau", 2.0f, 0.0f, 1.5f, 0.025f, block::BlockId::RED_SAND, block::BlockId::WHITE_TERRACOTTA, block::BlockId::GRAVEL},
    {40, "small_end_islands", 0.5f, 0.5f, 0.1f, 0.2f, block::BlockId::END_STONE, block::BlockId::END_STONE, block::BlockId::END_STONE},
    {41, "end_midlands", 0.5f, 0.5f, 0.1f, 0.2f, block::BlockId::END_STONE, block::BlockId::END_STONE, block::BlockId::END_STONE},
    {42, "end_highlands", 0.5f, 0.5f, 0.1f, 0.2f, block::BlockId::END_STONE, block::BlockId::END_STONE, block::BlockId::END_STONE},
    {43, "end_barrens", 0.5f, 0.5f, 0.1f, 0.2f, block::BlockId::END_STONE, block::BlockId::END_STONE, block::BlockId::END_STONE},
    {44, "warm_ocean", 0.5f, 0.5f, -1.0f, 0.1f, block::BlockId::SAND, block::BlockId::SAND, block::BlockId::SAND},
    {45, "lukewarm_ocean", 0.5f, 0.5f, -1.0f, 0.1f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::SAND},
    {46, "cold_ocean", 0.5f, 0.5f, -1.0f, 0.1f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {47, "deep_warm_ocean", 0.5f, 0.5f, -1.8f, 0.1f, block::BlockId::SAND, block::BlockId::SAND, block::BlockId::SAND},
    {48, "deep_lukewarm_ocean", 0.5f, 0.5f, -1.8f, 0.1f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::SAND},
    {49, "deep_cold_ocean", 0.5f, 0.5f, -1.8f, 0.1f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {50, "deep_frozen_ocean", 0.5f, 0.5f, -1.8f, 0.1f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {127, "the_void", 0.5f, 0.5f, 0.1f, 0.2f, block::BlockId::STONE, block::BlockId::STONE, block::BlockId::STONE},
    {129, "sunflower_plains", 0.8f, 0.4f, 0.125f, 0.05f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {130, "desert_lakes", 2.0f, 0.0f, 0.225f, 0.25f, block::BlockId::SAND, block::BlockId::SAND, block::BlockId::GRAVEL},
    {131, "gravelly_mountains", 0.2f, 0.3f, 1.0f, 0.5f, block::BlockId::GRAVEL, block::BlockId::STONE, block::BlockId::GRAVEL},
    {132, "flower_forest", 0.7f, 0.8f, 0.1f, 0.4f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {133, "taiga_mountains", 0.25f, 0.8f, 0.3f, 0.4f, block::BlockId::PODZOL, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {134, "swamp_hills", 0.8f, 0.9f, -0.1f, 0.3f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {140, "ice_spikes", 0.0f, 0.5f, 0.425f, 0.45f, block::BlockId::SNOW_BLOCK, block::BlockId::DIRT, block::BlockId::ICE},
    {149, "modified_jungle", 0.95f, 0.9f, 0.2f, 0.4f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {151, "modified_jungle_edge", 0.95f, 0.8f, 0.2f, 0.4f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {155, "tall_birch_forest", 0.6f, 0.6f, 0.2f, 0.4f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {156, "tall_birch_hills", 0.6f, 0.6f, 0.55f, 0.5f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {157, "dark_forest_hills", 0.7f, 0.8f, 0.2f, 0.4f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {158, "snowy_taiga_mountains", -0.5f, 0.4f, 0.3f, 0.4f, block::BlockId::SNOW_BLOCK, block::BlockId::PODZOL, block::BlockId::ICE},
    {160, "giant_spruce_taiga", 0.25f, 0.8f, 0.2f, 0.2f, block::BlockId::PODZOL, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {161, "giant_spruce_taiga_hills", 0.25f, 0.8f, 0.2f, 0.2f, block::BlockId::PODZOL, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {162, "modified_gravelly_mountains", 0.2f, 0.3f, 1.0f, 0.5f, block::BlockId::GRAVEL, block::BlockId::STONE, block::BlockId::GRAVEL},
    {163, "shattered_savanna", 1.1f, 0.0f, 0.3625f, 1.225f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {164, "shattered_savanna_plateau", 1.0f, 0.0f, 1.05f, 1.2125f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {165, "eroded_badlands", 2.0f, 0.0f, 0.1f, 0.2f, block::BlockId::RED_SAND, block::BlockId::WHITE_TERRACOTTA, block::BlockId::GRAVEL},
    {166, "modified_wooded_badlands_plateau", 2.0f, 0.0f, 0.45f, 0.3f, block::BlockId::RED_SAND, block::BlockId::WHITE_TERRACOTTA, block::BlockId::GRAVEL},
    {167, "modified_badlands_plateau", 2.0f, 0.0f, 0.45f, 0.3f, block::BlockId::RED_SAND, block::BlockId::WHITE_TERRACOTTA, block::BlockId::GRAVEL},
    {168, "bamboo_jungle", 0.95f, 0.9f, 0.1f, 0.2f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL},
    {169, "bamboo_jungle_hills", 0.95f, 0.9f, 0.45f, 0.3f, block::BlockId::GRASS_BLOCK, block::BlockId::DIRT, block::BlockId::GRAVEL}
};

const BiomeDefinition& biomeOrPlains(std::uint8_t id) {
    const auto found = std::find_if(BIOMES.begin(), BIOMES.end(), [id](const BiomeDefinition& biome) {
        return biome.id == id;
    });
    return found == BIOMES.end() ? BIOMES[1] : *found;
}

}

const std::vector<BiomeDefinition>& BiomeRegistry::all() { return BIOMES; }

const BiomeDefinition& BiomeRegistry::fromRawId(std::uint8_t id) { return biomeOrPlains(id); }

std::uint32_t BiomeRegistry::waterColorFor(std::uint8_t id) {
    // Values ported from the Java biome classes' waterColor settings.
    switch (id) {
        case 6:  case 134: return 6388580;  // swamp, swamp_hills (0x617B64)
        case 10: case 11: case 50: return 3750089;  // frozen ocean/river
        case 26: case 30: case 31:
        case 46: case 49: case 158: return 4020182; // cold variants
        case 44: case 47: return 4445678;  // warm ocean
        case 45: case 48: return 4566514;  // lukewarm ocean
        default: return 4159204;           // 0x3F76E4 — Java default
    }
}

const BiomeDefinition& BiomeRegistry::fromName(const std::string& name) {
    const std::string normalized = name.rfind("minecraft:", 0) == 0 ? name.substr(10) : name;
    const auto found = std::find_if(BIOMES.begin(), BIOMES.end(), [&](const BiomeDefinition& biome) {
        return biome.name == normalized;
    });
    return found == BIOMES.end() ? BIOMES[1] : *found;
}

const BiomeDefinition& BiomeRegistry::selectOverworld(double temperature, double rainfall,
                                                       double continentalness, double elevation,
                                                       std::uint32_t variant) {
    std::uint8_t id = 1;
    const std::uint32_t choice = variant % 100;
    if (continentalness < -0.52) {
        if (temperature < -0.35) id = continentalness < -0.72 ? 50 : 10;
        else if (temperature > 0.35) id = continentalness < -0.72 ? 47 : 44;
        else id = continentalness < -0.72 ? 24 : 0;
        if (choice < 7) id = 7;
        else if (choice < 12 && temperature < -0.3) id = 46;
        else if (choice < 17 && temperature > 0.3) id = 45;
    } else if (continentalness < -0.35) {
        if (temperature < -0.3) id = 26;
        else if (temperature > 0.5) id = 16;
        else id = choice % 2 == 0 ? 25 : 16;
    } else if (temperature < -0.45) {
        id = rainfall > 0.15 ? 30 : 12;
        if (choice < 12) id = 140;
        else if (choice < 28) id = 31;
        else if (elevation > 0.4) id = 158;
    } else if (elevation > 0.48) {
        if (temperature < -0.2) id = choice % 2 == 0 ? 13 : 158;
        else if (temperature > 0.55 && rainfall < -0.15) id = choice % 2 == 0 ? 17 : 36;
        else if (rainfall > 0.35) id = choice % 3 == 0 ? 131 : choice % 3 == 1 ? 18 : 19;
        else id = choice % 3 == 0 ? 3 : choice % 3 == 1 ? 20 : 34;
    } else if (temperature > 0.42 && rainfall < -0.30) {
        if (temperature > 0.68 && choice < 36) id = choice % 2 == 0 ? 2 : 17;
        else if (choice < 30) id = choice % 3 == 0 ? 37 : choice % 3 == 1 ? 38 : 39;
        else if (choice < 48) id = choice % 2 == 0 ? 165 : 166;
        else id = choice % 2 == 0 ? 35 : 163;
    } else if (temperature > 0.42 && rainfall > 0.35) {
        if (choice < 34) id = choice % 3 == 0 ? 21 : choice % 3 == 1 ? 168 : 22;
        else if (choice < 52) id = choice % 2 == 0 ? 23 : 151;
        else id = choice % 3 == 0 ? 149 : choice % 3 == 1 ? 132 : 29;
    } else if (rainfall > 0.45 && temperature < 0.42) {
        if (temperature < 0.05) id = choice % 3 == 0 ? 5 : choice % 3 == 1 ? 32 : 160;
        else if (choice < 18) id = 6;
        else if (choice < 38) id = choice % 2 == 0 ? 4 : 27;
        else if (choice < 55) id = choice % 2 == 0 ? 28 : 155;
        else if (choice < 68) id = choice % 2 == 0 ? 29 : 157;
        else id = choice % 3 == 0 ? 132 : choice % 3 == 1 ? 18 : 19;
    } else if (rainfall < -0.28) {
        id = temperature > 0.25 ? 35 : 1;
        if (choice < 18 && temperature > 0.2) id = 36;
        else if (choice < 28 && temperature > 0.2) id = choice % 2 == 0 ? 163 : 164;
    } else {
        if (choice < 18) id = 129;
        else if (choice < 25) id = 14;
        else if (choice < 38) id = choice % 2 == 0 ? 1 : 4;
        else id = choice % 3 == 0 ? 27 : choice % 3 == 1 ? 5 : 35;
    }

    return biomeOrPlains(id);
}

}