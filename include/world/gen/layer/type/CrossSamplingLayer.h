#pragma once

// Port of net.minecraft.world.biome.layer.type.CrossSamplingLayer +
// ParentedLayer + NorthWestCoordinateTransformer.
// With transform(t) = t-1 the five parent lookups resolve to:
//   n = parent(x, z-1), e = parent(x+1, z), s = parent(x, z+1),
//   w = parent(x-1, z), center = parent(x, z)

#include "world/gen/layer/util/CachingLayerContext.h"
#include "world/gen/layer/util/Layer.h"

#include <memory>
#include <utility>

namespace world::gen::layer::type {

template <typename Body>
util::LayerFactory crossLayer(std::shared_ptr<util::LayerSampleContext> ctx,
                              Body&& body, util::LayerFactory parent) {
    return [ctx, body = std::forward<Body>(body), parent]() mutable -> util::Sampler {
        util::Sampler p = parent();
        auto c = ctx;
        return c->createSampler([c, body, p](int x, int z) mutable {
            c->initSeed(x, z);
            return body(*c,
                        p(x, z - 1), p(x + 1, z), p(x, z + 1),
                        p(x - 1, z), p(x, z));
        }, p);
    };
}

} // namespace world::gen::layer::type
