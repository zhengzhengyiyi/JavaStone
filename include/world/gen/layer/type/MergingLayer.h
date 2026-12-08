#pragma once

// Port of net.minecraft.world.biome.layer.type.MergingLayer — two parent
// samplers; the body performs its own coordinate transforms when sampling
// them (Java MergingLayer.sample receives the raw LayerSamplers).

#include "world/gen/layer/util/CachingLayerContext.h"
#include "world/gen/layer/util/Layer.h"

#include <memory>
#include <utility>

namespace world::gen::layer::type {

template <typename Body>
util::LayerFactory mergingLayer(std::shared_ptr<util::LayerSampleContext> ctx,
                                Body&& body, util::LayerFactory parent1,
                                util::LayerFactory parent2) {
    return [ctx, body = std::forward<Body>(body), parent1, parent2]() mutable -> util::Sampler {
        util::Sampler p1 = parent1();
        util::Sampler p2 = parent2();
        auto c = ctx;
        return c->createSampler([c, body, p1, p2](int x, int z) mutable {
            c->initSeed(x, z);
            return body(*c, p1, p2, x, z);
        }, p1, p2);
    };
}

} // namespace world::gen::layer::type
