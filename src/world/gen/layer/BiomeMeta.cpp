#include "world/gen/layer/LayersInternal.h"

#include "world/gen/BiomeRegistry.h"

#include <array>
#include <unordered_map>

namespace world::gen::layer {

namespace {

// Java Biome.Category per Registry.BIOME raw id.
int categoryFor(int id) {
    switch (id) {
        case 0: case 10: case 24: case 44: case 45: case 46:
        case 47: case 48: case 49: case 50:
            return static_cast<int>(BiomeCategory::Ocean);
        case 7: case 11:
            return static_cast<int>(BiomeCategory::River);
        case 21: case 22: case 23: case 149: case 151: case 168: case 169:
            return static_cast<int>(BiomeCategory::Jungle);
        case 14: case 15:
            return static_cast<int>(BiomeCategory::Mushroom);
        case 1: case 129:
            return static_cast<int>(BiomeCategory::Plains);
        case 2: case 17: case 130:
            return static_cast<int>(BiomeCategory::Desert);
        case 3: case 20: case 34: case 131: case 162:
            return static_cast<int>(BiomeCategory::ExtremeHills);
        case 4: case 18: case 27: case 28: case 29: case 132:
        case 155: case 156: case 157:
            return static_cast<int>(BiomeCategory::Forest);
        case 5: case 19: case 30: case 31: case 32: case 33:
        case 133: case 158: case 160: case 161:
            return static_cast<int>(BiomeCategory::Taiga);
        case 6: case 134:
            return static_cast<int>(BiomeCategory::Swamp);
        case 37: case 38: case 39: case 165: case 166: case 167:
            return static_cast<int>(BiomeCategory::Mesa);
        case 35: case 36: case 163: case 164:
            return static_cast<int>(BiomeCategory::Savanna);
        case 16: case 26:
            return static_cast<int>(BiomeCategory::Beach);
        case 12: case 13: case 140:
            return static_cast<int>(BiomeCategory::Icy);
        case 8:
            return static_cast<int>(BiomeCategory::Nether);
        case 9: case 40: case 41: case 42: case 43:
            return static_cast<int>(BiomeCategory::TheEnd);
        default:
            return static_cast<int>(BiomeCategory::None); // 25 stone_shore, 127 the_void
    }
}

// Java Biome.Precipitation == SNOW.
bool snowPrecipitation(int id) {
    switch (id) {
        case 10: case 11: case 12: case 13: case 26:
        case 30: case 31: case 140: case 158:
            return true;
        default:
            return false;
    }
}

// Biome.PARENT_BIOME_ID_MAP — parent raw id per child id (-1 = no parent).
int parentFor(int id) {
    switch (id) {
        case 157: return 29;  // dark_forest_hills -> dark_forest
        case 130: return 2;   // desert_lakes -> desert
        case 165: return 37;  // eroded_badlands -> badlands
        case 132: return 4;   // flower_forest -> forest
        case 160: return 32;  // giant_spruce_taiga -> giant_tree_taiga
        case 161: return 33;  // giant_spruce_taiga_hills -> giant_tree_taiga_hills
        case 131: return 3;   // gravelly_mountains -> mountains
        case 140: return 12;  // ice_spikes -> snowy_tundra
        case 167: return 39;  // modified_badlands_plateau -> badlands_plateau
        case 162: return 34;  // modified_gravelly_mountains -> wooded_mountains
        case 149: return 21;  // modified_jungle -> jungle
        case 151: return 23;  // modified_jungle_edge -> jungle_edge
        case 166: return 38;  // modified_wooded_badlands_plateau -> wooded_badlands_plateau
        case 163: return 35;  // shattered_savanna -> savanna
        case 164: return 36;  // shattered_savanna_plateau -> savanna_plateau
        case 158: return 30;  // snowy_taiga_mountains -> snowy_taiga
        case 129: return 1;   // sunflower_plains -> plains
        case 134: return 6;   // swamp_hills -> swamp
        case 133: return 5;   // taiga_mountains -> taiga
        case 155: return 27;  // tall_birch_forest -> birch_forest
        case 156: return 28;  // tall_birch_hills -> birch_forest_hills
        default: return -1;
    }
}

// Java ids used by the layer logic.
constexpr int MUSHROOM_FIELDS_ID = 14;
constexpr int MUSHROOM_FIELD_SHORE_ID = 15;
constexpr int BADLANDS_PLATEAU_ID = 39;
constexpr int WOODED_BADLANDS_PLATEAU_ID = 38;

} // namespace

int biomeCategory(int id) {
    if (id < 0 || id > 255) return -1;
    return categoryFor(id);
}

bool biomePrecipitationIsSnow(int id) {
    return snowPrecipitation(id);
}

int biomeParentId(int id) {
    return parentFor(id);
}

int modifiedParentId(int id) {
    // Biome.getModifiedBiome -> PARENT_BIOME_ID_MAP lookup.
    return parentFor(id);
}

TemperatureGroup biomeTemperatureGroup(int id) {
    if (biomeCategory(id) == static_cast<int>(BiomeCategory::Ocean))
        return TemperatureGroup::Ocean;
    const auto& def = BiomeRegistry::fromRawId(static_cast<std::uint8_t>(id));
    if (static_cast<double>(def.temperature) < 0.2) return TemperatureGroup::Cold;
    if (static_cast<double>(def.temperature) < 1.0) return TemperatureGroup::Medium;
    return TemperatureGroup::Warm;
}

bool areSimilar(int id1, int id2) {
    if (id1 == id2) return true;
    const int c1 = biomeCategory(id1);
    const int c2 = biomeCategory(id2);
    if (c1 < 0 || c2 < 0) return false;
    if (id1 == WOODED_BADLANDS_PLATEAU_ID || id1 == BADLANDS_PLATEAU_ID) {
        return id2 == WOODED_BADLANDS_PLATEAU_ID || id2 == BADLANDS_PLATEAU_ID;
    }
    const auto cat1 = static_cast<BiomeCategory>(c1);
    const auto cat2 = static_cast<BiomeCategory>(c2);
    if (cat1 != BiomeCategory::None && cat2 != BiomeCategory::None && cat1 == cat2)
        return true;
    return id1 == id2;
}

bool isOcean(int id) {
    return id == WARM_OCEAN_ID || id == LUKEWARM_OCEAN_ID || id == OCEAN_ID ||
           id == COLD_OCEAN_ID || id == FROZEN_OCEAN_ID ||
           id == DEEP_WARM_OCEAN_ID || id == DEEP_LUKEWARM_OCEAN_ID ||
           id == DEEP_OCEAN_ID || id == DEEP_COLD_OCEAN_ID ||
           id == DEEP_FROZEN_OCEAN_ID;
}

bool isShallowOcean(int id) {
    return id == WARM_OCEAN_ID || id == LUKEWARM_OCEAN_ID || id == OCEAN_ID ||
           id == COLD_OCEAN_ID || id == FROZEN_OCEAN_ID;
}

} // namespace world::gen::layer
