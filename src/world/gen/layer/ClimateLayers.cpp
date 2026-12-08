#include "world/gen/layer/LayersInternal.h"

#include "world/gen/layer/type/CrossSamplingLayer.h"
#include "world/gen/layer/type/DiagonalCrossSamplingLayer.h"
#include "world/gen/layer/type/IdentitySamplingLayer.h"
#include "world/gen/layer/type/ParentedLayer.h"
#include "world/gen/layer/type/SouthEastSamplingLayer.h"
#include "world/gen/layer/util/CachingLayerContext.h"

namespace world::gen::layer {


namespace {

// AddClimateLayers nested enums.

// AddSpecialBiomesLayer (IdentitySamplingLayer)
util::LayerFactory addSpecialBiomesImpl(std::int64_t seed, std::int64_t salt,
                                        util::LayerFactory parent) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::identityLayer(ctx,
        [](util::LayerRandomnessSource& context, int value) {
            if (!isShallowOcean(value) && context.nextInt(13) == 0) {
                value |= (1 + context.nextInt(15)) << 8 & 0xF00;
            }
            return value;
        }, parent);
}

// AddCoolBiomesLayer (CrossSamplingLayer)
util::LayerFactory addCoolBiomesImpl(std::int64_t seed, std::int64_t salt,
                                     util::LayerFactory parent) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::crossLayer(ctx,
        [](util::LayerRandomnessSource&, int n, int e, int s, int w, int center) {
            if (center == 4 &&
                (n == 1 || e == 1 || w == 1 || s == 1 || n == 2 || e == 2 ||
                 w == 2 || s == 2)) {
                return 3;
            }
            return center;
        }, parent);
}

// AddTemperateBiomesLayer (CrossSamplingLayer)
util::LayerFactory addTemperateBiomesImpl(std::int64_t seed, std::int64_t salt,
                                          util::LayerFactory parent) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::crossLayer(ctx,
        [](util::LayerRandomnessSource&, int n, int e, int s, int w, int center) {
            if (center == 1 &&
                (n == 3 || e == 3 || w == 3 || s == 3 || n == 4 || e == 4 ||
                 w == 4 || s == 4)) {
                return 2;
            }
            return center;
        }, parent);
}

} // namespace

// ============================================================
// AddClimateLayers.AddTemperateBiomesLayer
// ============================================================
util::LayerFactory addTemperateBiomesLayer(std::int64_t seed, std::int64_t salt,
                                           util::LayerFactory parent) {
    return addTemperateBiomesImpl(seed, salt, std::move(parent));
}

// ============================================================
// AddClimateLayers.AddCoolBiomesLayer
// ============================================================
util::LayerFactory addCoolBiomesLayer(std::int64_t seed, std::int64_t salt,
                                      util::LayerFactory parent) {
    return addCoolBiomesImpl(seed, salt, std::move(parent));
}

// ============================================================
// AddClimateLayers.AddSpecialBiomesLayer
// ============================================================
util::LayerFactory addSpecialBiomesLayer(std::int64_t seed, std::int64_t salt,
                                         util::LayerFactory parent) {
    return addSpecialBiomesImpl(seed, salt, std::move(parent));
}

// ============================================================
// AddDeepOceanLayer (CrossSamplingLayer)
// ============================================================
util::LayerFactory addDeepOceanLayer(std::int64_t seed, std::int64_t salt,
                                     util::LayerFactory parent) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::crossLayer(ctx,
        [](util::LayerRandomnessSource&, int n, int e, int s, int w, int center) {
            if (isShallowOcean(center)) {
                int i = 0;
                if (isShallowOcean(n)) ++i;
                if (isShallowOcean(e)) ++i;
                if (isShallowOcean(w)) ++i;
                if (isShallowOcean(s)) ++i;
                if (i > 3) {
                    if (center == WARM_OCEAN_ID) return DEEP_WARM_OCEAN_ID;
                    if (center == LUKEWARM_OCEAN_ID) return DEEP_LUKEWARM_OCEAN_ID;
                    if (center == OCEAN_ID) return DEEP_OCEAN_ID;
                    if (center == COLD_OCEAN_ID) return DEEP_COLD_OCEAN_ID;
                    if (center == FROZEN_OCEAN_ID) return DEEP_FROZEN_OCEAN_ID;
                    return DEEP_OCEAN_ID;
                }
            }
            return center;
        }, parent);
}

// ============================================================
// AddMushroomIslandLayer (DiagonalCrossSamplingLayer)
// ============================================================
util::LayerFactory addMushroomIslandLayer(std::int64_t seed, std::int64_t salt,
                                          util::LayerFactory parent) {
    constexpr int MUSHROOM_FIELDS_ID = 14;
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::diagonalCrossLayer(ctx,
        [](util::LayerRandomnessSource& context, int sw, int se, int ne, int nw,
           int center) {
            if (isShallowOcean(center) && isShallowOcean(nw) && isShallowOcean(sw) &&
                isShallowOcean(ne) && isShallowOcean(se) &&
                context.nextInt(100) == 0) {
                return MUSHROOM_FIELDS_ID;
            }
            return center;
        }, parent);
}

// ============================================================
// SimpleLandNoiseLayer (IdentitySamplingLayer)
// ============================================================
util::LayerFactory simpleLandNoiseLayer(std::int64_t seed, std::int64_t salt,
                                        util::LayerFactory parent) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::identityLayer(ctx,
        [](util::LayerRandomnessSource& context, int value) {
            return isShallowOcean(value) ? value
                                         : context.nextInt(299999) + 2;
        }, parent);
}

// ============================================================
// SetBaseBiomesLayer (IdentitySamplingLayer)
// generatorType = DEFAULT (not DEFAULT_1_1), config.forcedBiome = -1,
// so chosenGroup1 = DRY_BIOMES and no forced override.
// ============================================================
util::LayerFactory setBaseBiomesLayer(std::int64_t seed, std::int64_t salt,
                                      util::LayerFactory parent) {
    constexpr int BIRCH_FOREST_ID = 27;
    constexpr int DESERT_ID = 2;
    constexpr int MOUNTAINS_ID = 3;
    constexpr int FOREST_ID = 4;
    constexpr int SNOWY_TUNDRA_ID = 12;
    constexpr int JUNGLE_ID = 21;
    constexpr int BADLANDS_PLATEAU_ID = 39;
    constexpr int WOODED_BADLANDS_PLATEAU_ID = 38;
    constexpr int MUSHROOM_FIELDS_ID = 14;
    constexpr int PLAINS_ID = 1;
    constexpr int GIANT_TREE_TAIGA_ID = 32;
    constexpr int DARK_FOREST_ID = 29;
    constexpr int SAVANNA_ID = 35;
    constexpr int SWAMP_ID = 6;
    constexpr int TAIGA_ID = 5;
    constexpr int SNOWY_TAIGA_ID = 30;

    static const int DRY_BIOMES[] = {DESERT_ID, DESERT_ID, DESERT_ID,
                                     SAVANNA_ID, SAVANNA_ID, PLAINS_ID};
    static const int TEMPERATE_BIOMES[] = {FOREST_ID, DARK_FOREST_ID,
                                           MOUNTAINS_ID, PLAINS_ID,
                                           BIRCH_FOREST_ID, SWAMP_ID};
    static const int COOL_BIOMES[] = {FOREST_ID, MOUNTAINS_ID, TAIGA_ID,
                                      PLAINS_ID};
    static const int SNOWY_BIOMES[] = {SNOWY_TUNDRA_ID, SNOWY_TUNDRA_ID,
                                       SNOWY_TUNDRA_ID, SNOWY_TAIGA_ID};

    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::identityLayer(ctx,
        [](util::LayerRandomnessSource& context, int value) {
            const int i = (value & 0xF00) >> 8;
            value &= 0xFFFFF0FF;
            if (isOcean(value) || value == MUSHROOM_FIELDS_ID) return value;
            switch (value) {
                case 1:
                    if (i > 0) {
                        return context.nextInt(3) == 0 ? BADLANDS_PLATEAU_ID
                                                       : WOODED_BADLANDS_PLATEAU_ID;
                    }
                    return DRY_BIOMES[context.nextInt(6)];
                case 2:
                    if (i > 0) return JUNGLE_ID;
                    return TEMPERATE_BIOMES[context.nextInt(6)];
                case 3:
                    if (i > 0) return GIANT_TREE_TAIGA_ID;
                    return COOL_BIOMES[context.nextInt(4)];
                case 4:
                    return SNOWY_BIOMES[context.nextInt(4)];
            }
            return MUSHROOM_FIELDS_ID;
        }, parent);
}

// ============================================================
// AddBambooJungleLayer (SouthEastSamplingLayer)
// ============================================================
util::LayerFactory addBambooJungleLayer(std::int64_t seed, std::int64_t salt,
                                        util::LayerFactory parent) {
    constexpr int JUNGLE_ID = 21;
    constexpr int BAMBOO_JUNGLE_ID = 168;
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::southEastLayer(ctx,
        [](util::LayerRandomnessSource& context, int se) {
            if (context.nextInt(10) == 0 && se == JUNGLE_ID) {
                return BAMBOO_JUNGLE_ID;
            }
            return se;
        }, parent);
}

// ============================================================
// AddSunflowerPlainsLayer (SouthEastSamplingLayer)
// ============================================================
util::LayerFactory addSunflowerPlainsLayer(std::int64_t seed, std::int64_t salt,
                                           util::LayerFactory parent) {
    constexpr int PLAINS_ID = 1;
    constexpr int SUNFLOWER_PLAINS = 129;
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::southEastLayer(ctx,
        [](util::LayerRandomnessSource& context, int se) {
            if (context.nextInt(57) == 0 && se == PLAINS_ID) {
                return SUNFLOWER_PLAINS;
            }
            return se;
        }, parent);
}

} // namespace world::gen::layer
