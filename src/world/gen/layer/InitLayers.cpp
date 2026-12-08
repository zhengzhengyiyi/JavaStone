#include "world/gen/layer/LayersInternal.h"

#include "world/gen/layer/type/InitLayer.h"
#include "world/gen/layer/util/CachingLayerContext.h"

namespace world::gen::layer {


// ============================================================
// ContinentLayer (InitLayer)
// ============================================================
util::LayerFactory continentLayer(std::int64_t seed, std::int64_t salt) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::initLayer(ctx, [](util::LayerRandomnessSource& context, int x, int y) {
        if (x == 0 && y == 0) return 1;
        return context.nextInt(10) == 0 ? 1 : OCEAN_ID;
    });
}

// ============================================================
// OceanTemperatureLayer (InitLayer)
// ============================================================
util::LayerFactory oceanTemperatureLayer(std::int64_t seed, std::int64_t salt) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::initLayer(ctx, [](util::LayerRandomnessSource& context, int x, int y) {
        auto* noise = context.noiseSampler();
        const double d = noise->sample(static_cast<double>(x) / 8.0,
                                       static_cast<double>(y) / 8.0,
                                       0.0, 0.0, 0.0);
        if (d > 0.4) return WARM_OCEAN_ID;
        if (d > 0.2) return LUKEWARM_OCEAN_ID;
        if (d < -0.4) return FROZEN_OCEAN_ID;
        if (d < -0.2) return COLD_OCEAN_ID;
        return OCEAN_ID;
    });
}

} // namespace world::gen::layer
