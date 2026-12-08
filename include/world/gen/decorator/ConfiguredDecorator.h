#pragma once

// ConfiguredDecorator + DecoratedFeature — ports of
// net.minecraft.world.gen.decorator.ConfiguredDecorator and
// net.minecraft.world.gen.feature.{DecoratedFeature,DecoratedFeatureConfig}.

#include "world/gen/decorator/Decorator.h"
#include "world/gen/feature/Feature.h"

#include <memory>
#include <string>

class Random;

namespace world::gen::decorator {

// Java ConfiguredDecorator — a Decorator plus its config.
struct ConfiguredDecorator {
    const DecoratorBase* decorator = nullptr;
    std::shared_ptr<const DecoratorConfig> config;

    bool generate(feature::FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const feature::ConfiguredFeature& configuredFeature) const {
        return decorator && config &&
               decorator->generate(world, random, *config, pos,
                                   configuredFeature);
    }
};

// Helpers to build ConfiguredDecorators from registry names.
ConfiguredDecorator configuredDecorator(const std::string& name,
                                         std::shared_ptr<const DecoratorConfig> config);

} // namespace world::gen::decorator

namespace world::gen::feature {

// Java DecoratedFeatureConfig — a ConfiguredFeature wrapped with a
// ConfiguredDecorator.
struct DecoratedFeatureConfig : FeatureConfig {
    ConfiguredFeature feature;
    decorator::ConfiguredDecorator decorator;
};

// Java DecoratedFeature — runs the decorator over the inner feature.
class DecoratedFeature final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override;
};

extern const DecoratedFeature DECORATED_FEATURE;

} // namespace world::gen::feature
