#pragma once

// Port of net.minecraft.world.biome.layer.type.SouthEastSamplingLayer +
// ParentedLayer + NorthWestCoordinateTransformer.
// transformX/Z subtract 1, so parent(x+1-1, z+1-1) = parent(x, z);
// body receives that single "se" value.

#include "world/gen/layer/util/CachingLayerContext.h"
#include "world/gen/layer/util/Layer.h"

#include <memory>
#include <utility>

namespace world::gen::layer::type {

template <typename Body>
util::LayerFactory southEastLayer(std::shared_ptr<util::LayerSampleContext> ctx,
                                  Body&& body, util::LayerFactory parent) {
    return [ctx, body = std::forward<Body>(body), parent]() mutable -> util::Sampler {
        util::Sampler p = parent();
        auto c = ctx;
        return c->createSampler([c, body, p](int x, int z) mutable {
            c->initSeed(x, z);
            return body(*c, p(x, z));
        }, p);
    };
}

} // namespace world::gen::layer::type
