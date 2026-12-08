#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "world/gen/feature/FeatureWorld.h"

class Random;
namespace Math {
class BlockPos;
}

namespace world::gen::feature {

// Java GenerationStep.Feature — the ordinal feeds ChunkRandom.setFeatureSeed
// so declaration order must match vanilla exactly.
enum class FeatureStep : int {
    RAW_GENERATION = 0,
    LOCAL_MODIFICATIONS = 1,
    UNDERGROUND_STRUCTURES = 2,
    SURFACE_STRUCTURES = 3,
    UNDERGROUND_ORES = 4,
    UNDERGROUND_DECORATION = 5,
    VEGETAL_DECORATION = 6,
    TOP_LAYER_MODIFICATION = 7
};

// Java GenerationStep.Carver.
enum class CarverStep : int { AIR = 0, LIQUID = 1 };

class FeatureConfig {
public:
    virtual ~FeatureConfig() = default;
};

// ---- Feature configs (net.minecraft.world.gen.feature.*Config) ----

struct DefaultFeatureConfig : FeatureConfig {};

struct LakeFeatureConfig : FeatureConfig {
    std::uint16_t state = 0;  // fluid block id placed in the lake
    LakeFeatureConfig() = default;
    explicit LakeFeatureConfig(std::uint16_t s) : state(s) {}
};

struct OreFeatureConfig : FeatureConfig {
    enum class Target : int { NATURAL_STONE = 0, NETHERRACK = 1 };
    Target target = Target::NATURAL_STONE;
    int size = 0;
    std::uint16_t state = 0;  // block id placed for ore
    OreFeatureConfig() = default;
    // Java OreFeatureConfig(Target, BlockState, int size) — state before size.
    OreFeatureConfig(Target t, std::uint16_t s, int sz)
        : target(t), size(sz), state(s) {}
};

struct EmeraldOreFeatureConfig : FeatureConfig {
    std::uint16_t target = 0;  // block id that gets replaced
    std::uint16_t state = 0;   // block id placed (emerald ore)
    EmeraldOreFeatureConfig() = default;
    EmeraldOreFeatureConfig(std::uint16_t t, std::uint16_t s)
        : target(t), state(s) {}
};

struct DiskFeatureConfig : FeatureConfig {
    std::uint16_t state = 0;
    int radius = 0;
    int ySize = 0;
    std::vector<std::uint16_t> targets;  // block ids replaced by `state`
    DiskFeatureConfig() = default;
    DiskFeatureConfig(std::uint16_t s, int r, int y,
                      std::vector<std::uint16_t> t)
        : state(s), radius(r), ySize(y), targets(std::move(t)) {}
};

// ---- Feature / ConfiguredFeature ----

// Java Feature<FC>. `generate` receives the type-erased config; each
// implementation static_casts to its own config type.
class Feature {
public:
    virtual ~Feature() = default;
    virtual bool generate(FeatureWorld& world, Random& random,
                          const Math::BlockPos& pos,
                          const FeatureConfig& config) const = 0;
};

// Java Registry.FEATURE lookup — returns nullptr for unimplemented
// features (callers skip those entries).
const Feature* featureByName(const std::string& name);

// Java ConfiguredFeature — a Feature plus its config.
struct ConfiguredFeature {
    const Feature* feature = nullptr;
    std::shared_ptr<const FeatureConfig> config;

    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos) const {
        return feature && config &&
               feature->generate(world, random, pos, *config);
    }
};

} // namespace world::gen::feature
