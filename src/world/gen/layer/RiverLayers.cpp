#include "world/gen/layer/LayersInternal.h"

#include "world/gen/layer/type/CrossSamplingLayer.h"
#include "world/gen/layer/type/MergingLayer.h"
#include "world/gen/layer/util/CachingLayerContext.h"

namespace world::gen::layer {


namespace {

// AddRiversLayer ids
constexpr int FROZEN_RIVER_ID = 11;
constexpr int SNOWY_TUNDRA_ID = 12;
constexpr int MUSHROOM_FIELDS_ID = 14;
constexpr int MUSHROOM_FIELD_SHORE_ID = 15;
constexpr int RIVER_ID_LOCAL = 7;

} // namespace

// ============================================================
// NoiseToRiverLayer (CrossSamplingLayer)
// ============================================================
util::LayerFactory noiseToRiverLayer(std::int64_t seed, std::int64_t salt,
                                     util::LayerFactory parent) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::crossLayer(ctx,
        [](util::LayerRandomnessSource&, int n, int e, int s, int w, int center) {
            auto isValidForRiver = [](int value) {
                if (value >= 2) return 2 + (value & 1);
                return value;
            };
            const int i = isValidForRiver(center);
            if (i == isValidForRiver(w) && i == isValidForRiver(n) &&
                i == isValidForRiver(e) && i == isValidForRiver(s)) {
                return -1;
            }
            return RIVER_ID;
        }, parent);
}

// ============================================================
// SmoothenShorelineLayer (CrossSamplingLayer)
// ============================================================
util::LayerFactory smoothenShorelineLayer(std::int64_t seed, std::int64_t salt,
                                          util::LayerFactory parent) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::crossLayer(ctx,
        [](util::LayerRandomnessSource& context, int n, int e, int s, int w,
           int center) {
            const bool bl = e == w;
            const bool bl2 = n == s;
            if (bl == bl2) {
                if (bl) return context.nextInt(2) == 0 ? w : n;
                return center;
            }
            return bl ? w : n;
        }, parent);
}

// ============================================================
// AddRiversLayer (MergingLayer + IdentityCoordinateTransformer)
// ============================================================
util::LayerFactory addRiversLayer(std::int64_t seed, std::int64_t salt,
                                  util::LayerFactory land,
                                  util::LayerFactory rivers) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::mergingLayer(ctx,
        [](util::LayerRandomnessSource&, util::Sampler& sampler1,
           util::Sampler& sampler2, int x, int z) {
            const int i = sampler1(x, z);
            const int j = sampler2(x, z);
            if (isOcean(i)) return i;
            if (j == RIVER_ID_LOCAL) {
                if (i == SNOWY_TUNDRA_ID) return FROZEN_RIVER_ID;
                if (i == MUSHROOM_FIELDS_ID || i == MUSHROOM_FIELD_SHORE_ID) {
                    return MUSHROOM_FIELD_SHORE_ID;
                }
                return j & 0xFF;
            }
            return i;
        }, std::move(land), std::move(rivers));
}

// ============================================================
// ApplyOceanTemperatureLayer (MergingLayer + IdentityCoordinateTransformer)
// ============================================================
util::LayerFactory applyOceanTemperatureLayer(std::int64_t seed, std::int64_t salt,
                                              util::LayerFactory land,
                                              util::LayerFactory oceanTemp) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::mergingLayer(ctx,
        [](util::LayerRandomnessSource&, util::Sampler& sampler1,
           util::Sampler& sampler2, int x, int z) {
            const int i = sampler1(x, z);
            const int j = sampler2(x, z);
            if (!isOcean(i)) return i;
            for (int m = -8; m <= 8; m += 4) {
                for (int n = -8; n <= 8; n += 4) {
                    const int o = sampler1(x + m, z + n);
                    if (isOcean(o)) continue;
                    if (j == WARM_OCEAN_ID) return LUKEWARM_OCEAN_ID;
                    if (j != FROZEN_OCEAN_ID) continue;
                    return COLD_OCEAN_ID;
                }
            }
            if (i == DEEP_OCEAN_ID) {
                if (j == LUKEWARM_OCEAN_ID) return DEEP_LUKEWARM_OCEAN_ID;
                if (j == OCEAN_ID) return DEEP_OCEAN_ID;
                if (j == COLD_OCEAN_ID) return DEEP_COLD_OCEAN_ID;
                if (j == FROZEN_OCEAN_ID) return DEEP_FROZEN_OCEAN_ID;
            }
            return j;
        }, std::move(land), std::move(oceanTemp));
}

} // namespace world::gen::layer
