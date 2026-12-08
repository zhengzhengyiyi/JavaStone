#pragma once

#include "util/math/BlockPos.h"
#include "world/gen/decorator/DecoratorConfig.h"
#include "world/gen/feature/Feature.h"

#include <string>
#include <vector>

class Random;

namespace world::gen::feature {
class FeatureWorld;
}

namespace world::gen::decorator {

// Type-erased decorator base — the C++ equivalent of Java's
// Decorator<? extends DecoratorConfig> after generics erasure.
class DecoratorBase {
public:
    virtual ~DecoratorBase() = default;

    // Java Decorator.getPositions — returns the candidate positions in
    // world coordinates (decorators add chunk-local offsets to the
    // chunk origin BlockPos they receive).
    virtual std::vector<Math::BlockPos> getPositions(
        feature::FeatureWorld& world, Random& random,
        const DecoratorConfig& config,
        const Math::BlockPos& pos) const = 0;

    // Java Decorator.generate — for each candidate position, run the
    // wrapped ConfiguredFeature. Returns true if any placement
    // succeeded.
    bool generate(feature::FeatureWorld& world, Random& random,
                  const DecoratorConfig& config,
                  const Math::BlockPos& pos,
                  const feature::ConfiguredFeature& configuredFeature) const {
        bool any = false;
        for (const auto& p : getPositions(world, random, config, pos)) {
            any |= configuredFeature.generate(world, random, p);
        }
        return any;
    }
};

// Java Decorator<DC> — typed config access; getPositions implementations
// live in src/world/gen/decorator/Decorators.cpp.
template <typename DC>
class Decorator : public DecoratorBase {
public:
    std::vector<Math::BlockPos> getPositions(
        feature::FeatureWorld& world, Random& random,
        const DecoratorConfig& config,
        const Math::BlockPos& pos) const override {
        return positions(world, random, static_cast<const DC&>(config), pos);
    }

protected:
    virtual std::vector<Math::BlockPos> positions(
        feature::FeatureWorld& world, Random& random, const DC& config,
        const Math::BlockPos& pos) const = 0;
};

// Registry of every decorator singleton by Java registry name
// (e.g. "count_range", "lava_lake").
const DecoratorBase& decoratorByName(const std::string& name);

} // namespace world::gen::decorator
