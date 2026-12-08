#include "world/gen/layer/LayersInternal.h"

#include "world/gen/layer/type/CrossSamplingLayer.h"
#include "world/gen/layer/util/CachingLayerContext.h"

namespace world::gen::layer {


namespace {

// AddEdgeBiomesLayer ids (Registry.BIOME.getRawId(Biomes.*))
constexpr int BEACH_ID = 16;
constexpr int SNOWY_BEACH_ID = 26;
constexpr int DESERT_ID = 2;
constexpr int MOUNTAINS_ID = 3;
constexpr int WOODED_MOUNTAINS_ID = 34;
constexpr int FOREST_ID = 4;
constexpr int JUNGLE_ID = 21;
constexpr int JUNGLE_EDGE_ID = 23;
constexpr int JUNGLE_HILLS_ID = 22;
constexpr int BADLANDS_ID = 37;
constexpr int WOODED_BADLANDS_PLATEAU_ID = 38;
constexpr int BADLANDS_PLATEAU_ID = 39;
constexpr int ERODED_BADLANDS_ID = 165;
constexpr int MODIFIED_WOODED_BADLANDS_PLATEAU_ID = 166;
constexpr int MODIFIED_BADLANDS_PLATEAU_ID = 167;
constexpr int MUSHROOM_FIELDS_ID = 14;
constexpr int MUSHROOM_FIELD_SHORE_ID = 15;
constexpr int RIVER_ID_LOCAL = 7;
constexpr int MOUNTAIN_EDGE_ID = 20;
constexpr int STONE_SHORE_ID = 25;
constexpr int SWAMP_ID = 6;
constexpr int TAIGA_ID = 5;

bool isWooded(int id) {
    if (biomeCategory(id) == static_cast<int>(BiomeCategory::Jungle)) return true;
    return id == JUNGLE_EDGE_ID || id == JUNGLE_ID || id == JUNGLE_HILLS_ID ||
           id == FOREST_ID || id == TAIGA_ID || isOcean(id);
}

bool isBadlands(int id) {
    return id == BADLANDS_ID || id == WOODED_BADLANDS_PLATEAU_ID ||
           id == BADLANDS_PLATEAU_ID || id == ERODED_BADLANDS_ID ||
           id == MODIFIED_WOODED_BADLANDS_PLATEAU_ID ||
           id == MODIFIED_BADLANDS_PLATEAU_ID;
}

} // namespace

// ============================================================
// AddEdgeBiomesLayer (CrossSamplingLayer)
// ============================================================
util::LayerFactory addEdgeBiomesLayer(std::int64_t seed, std::int64_t salt,
                                      util::LayerFactory parent) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::crossLayer(ctx,
        [](util::LayerRandomnessSource&, int n, int e, int s, int w, int center) {
            if (center == MUSHROOM_FIELDS_ID) {
                if (isShallowOcean(n) || isShallowOcean(e) || isShallowOcean(s) ||
                    isShallowOcean(w)) {
                    return MUSHROOM_FIELD_SHORE_ID;
                }
            } else if (biomeCategory(center) ==
                       static_cast<int>(BiomeCategory::Jungle)) {
                if (!(isWooded(n) && isWooded(e) && isWooded(s) && isWooded(w))) {
                    return JUNGLE_EDGE_ID;
                }
                if (isOcean(n) || isOcean(e) || isOcean(s) || isOcean(w)) {
                    return BEACH_ID;
                }
            } else if (center == MOUNTAINS_ID || center == WOODED_MOUNTAINS_ID ||
                       center == MOUNTAIN_EDGE_ID) {
                if (!isOcean(center) &&
                    (isOcean(n) || isOcean(e) || isOcean(s) || isOcean(w))) {
                    return STONE_SHORE_ID;
                }
            } else if (biomePrecipitationIsSnow(center)) {
                if (!isOcean(center) &&
                    (isOcean(n) || isOcean(e) || isOcean(s) || isOcean(w))) {
                    return SNOWY_BEACH_ID;
                }
            } else if (center == BADLANDS_ID ||
                       center == WOODED_BADLANDS_PLATEAU_ID) {
                if (!(isOcean(n) || isOcean(e) || isOcean(s) || isOcean(w) ||
                      (isBadlands(n) && isBadlands(e) && isBadlands(s) &&
                       isBadlands(w)))) {
                    return DESERT_ID;
                }
            } else if (!isOcean(center) && center != RIVER_ID_LOCAL &&
                       center != SWAMP_ID &&
                       (isOcean(n) || isOcean(e) || isOcean(s) || isOcean(w))) {
                return BEACH_ID;
            }
            return center;
        }, parent);
}

// ============================================================
// EaseBiomeEdgeLayer (CrossSamplingLayer)
// ============================================================
util::LayerFactory easeBiomeEdgeLayer(std::int64_t seed, std::int64_t salt,
                                      util::LayerFactory parent) {
    constexpr int DESERT_ID = 2;
    constexpr int MOUNTAINS_ID = 3;
    constexpr int WOODED_MOUNTAINS_ID = 34;
    constexpr int SNOWY_TUNDRA_ID = 12;
    constexpr int JUNGLE_ID = 21;
    constexpr int BAMBOO_JUNGLE_ID = 168;
    constexpr int JUNGLE_EDGE_ID = 23;
    constexpr int BADLANDS_ID = 37;
    constexpr int BADLANDS_PLATEAU_ID = 39;
    constexpr int WOODED_BADLANDS_PLATEAU_ID = 38;
    constexpr int PLAINS_ID = 1;
    constexpr int GIANT_TREE_TAIGA_ID = 32;
    constexpr int MOUNTAIN_EDGE_ID = 20;
    constexpr int SWAMP_ID = 6;
    constexpr int TAIGA_ID = 5;
    constexpr int SNOWY_TAIGA_ID = 30;

    // method_15839: areSimilar OR same temperature group OR either MEDIUM.
    auto tempCompat = [](int a, int b) {
        if (areSimilar(a, b)) return true;
        const auto ga = biomeTemperatureGroup(a);
        const auto gb = biomeTemperatureGroup(b);
        return ga == gb || ga == TemperatureGroup::Medium ||
               gb == TemperatureGroup::Medium;
    };

    // method_15841: center similar to `n`; result = m if all four
    // neighbors similar to `n`, else `o`. Returns true when matched.
    auto method_15841 = [&](int& out, int n, int e, int s, int w, int center,
                            int nId, int oId) {
        if (!areSimilar(center, nId)) return false;
        out = (tempCompat(n, nId) && tempCompat(e, nId) &&
               tempCompat(s, nId) && tempCompat(w, nId))
                  ? center
                  : oId;
        return true;
    };
    // method_15840: center == n; result = m if all four neighbors similar.
    auto method_15840 = [&](int& out, int n, int e, int s, int w, int center,
                            int nId, int oId) {
        if (center != nId) return false;
        out = (areSimilar(n, nId) && areSimilar(e, nId) &&
               areSimilar(s, nId) && areSimilar(w, nId))
                  ? center
                  : oId;
        return true;
    };

    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::crossLayer(ctx,
        [tempCompat, method_15841, method_15840](
            util::LayerRandomnessSource&, int n, int e, int s, int w, int center) {
            int result = 0;
            if (method_15841(result, n, e, s, w, center, MOUNTAINS_ID,
                             MOUNTAIN_EDGE_ID) ||
                method_15840(result, n, e, s, w, center,
                             WOODED_BADLANDS_PLATEAU_ID, BADLANDS_ID) ||
                method_15840(result, n, e, s, w, center, BADLANDS_PLATEAU_ID,
                             BADLANDS_ID) ||
                method_15840(result, n, e, s, w, center, GIANT_TREE_TAIGA_ID,
                             TAIGA_ID)) {
                return result;
            }
            if (center == DESERT_ID &&
                (n == SNOWY_TUNDRA_ID || e == SNOWY_TUNDRA_ID ||
                 w == SNOWY_TUNDRA_ID || s == SNOWY_TUNDRA_ID)) {
                return WOODED_MOUNTAINS_ID;
            }
            if (center == SWAMP_ID) {
                if (n == DESERT_ID || e == DESERT_ID || w == DESERT_ID ||
                    s == DESERT_ID || n == SNOWY_TAIGA_ID || e == SNOWY_TAIGA_ID ||
                    w == SNOWY_TAIGA_ID || s == SNOWY_TAIGA_ID ||
                    n == SNOWY_TUNDRA_ID || e == SNOWY_TUNDRA_ID ||
                    w == SNOWY_TUNDRA_ID || s == SNOWY_TUNDRA_ID) {
                    return PLAINS_ID;
                }
                if (n == JUNGLE_ID || s == JUNGLE_ID || e == JUNGLE_ID ||
                    w == JUNGLE_ID || n == BAMBOO_JUNGLE_ID ||
                    s == BAMBOO_JUNGLE_ID || e == BAMBOO_JUNGLE_ID ||
                    w == BAMBOO_JUNGLE_ID) {
                    return JUNGLE_EDGE_ID;
                }
            }
            return center;
        }, parent);
}

} // namespace world::gen::layer
