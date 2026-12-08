#pragma once

// Port of net.minecraft.world.biome.layer.type.InitLayer — root layers
// with no parent (ContinentLayer, OceanTemperatureLayer).

#include "world/gen/layer/util/CachingLayerContext.h"
#include "world/gen/layer/util/Layer.h"

#include <memory>
#include <utility>

namespace world::gen::layer::type {

// body mirrors InitLayer.sample(LayerRandomnessSource, x, z).
template <typename Body>
util::LayerFactory initLayer(std::shared_ptr<util::LayerSampleContext> ctx, Body&& body) {
    return [ctx, body = std::forward<Body>(body)]() mutable -> util::Sampler {
        auto c = ctx;
        return c->createSampler([c, body](int x, int z) mutable {
            c->initSeed(x, z);
            return body(*c, x, z);
        });
    };
}

} // namespace world::gen::layer::type
