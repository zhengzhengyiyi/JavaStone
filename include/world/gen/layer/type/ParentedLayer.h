#pragma once

// Port of net.minecraft.world.biome.layer.type.ParentedLayer — a layer
// that samples its parent with custom coordinate transforms (ScaleLayer,
// CellScaleLayer). body mirrors ParentedLayer.sample(context, parent, x, z)
// and performs parent.sample(...) calls itself.

#include "world/gen/layer/util/CachingLayerContext.h"
#include "world/gen/layer/util/Layer.h"

#include <memory>
#include <utility>

namespace world::gen::layer::type {

template <typename Body>
util::LayerFactory parentedLayer(std::shared_ptr<util::LayerSampleContext> ctx,
                                 Body&& body, util::LayerFactory parent) {
    return [ctx, body = std::forward<Body>(body), parent]() mutable -> util::Sampler {
        util::Sampler p = parent();
        auto c = ctx;
        return c->createSampler([c, body, p](int x, int z) mutable {
            c->initSeed(x, z);
            return body(*c, p, x, z);
        }, p);
    };
}

} // namespace world::gen::layer::type
