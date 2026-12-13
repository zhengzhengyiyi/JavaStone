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

// Java TreeFeatureConfig flattened: trunk/leaves providers become block
// ids; trunk placer = StraightTrunkPlacer(baseHeight, randA, randB);
// foliage = BlobFoliagePlacer (kind 0), SpruceFoliagePlacer (kind 1) or
// PineFoliagePlacer (kind 2); minimumSize = TwoLayersFeatureSize(limit,
// lowerSize, upperSize). dynFoliageA/dynFoliageB carry the conifer
// placers' extra params: spruce trunk_height/random_trunk_height,
// pine height/random_height.
struct TreeFeatureConfig : FeatureConfig {
    std::uint16_t trunk = 0;
    std::uint16_t leaves = 0;
    int kind = 0;             // 0 = blob, 1 = spruce, 2 = pine
    int baseHeight = 0, randA = 0, randB = 0;
    int foliageHeight = 0;
    int radius = 0, radiusRand = 0;
    int offset = 0, offsetRand = 0;
    int dynFoliageA = 0, dynFoliageB = 0;
    int limit = 1, lowerSize = 0, upperSize = 1;
    int maxWaterDepth = 0;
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

// Java RandomPatchFeatureConfig + BlockPlacer: weighted state provider,
// scatter `tries` blocks inside +/-spread offsets of the decorator pos.
// placer: 0 = SimpleBlockPlacer, 1 = DoublePlantPlacer (two-block plant,
// half=lower/upper), 2 = ColumnPlacer (vertical column).
struct RandomPatchFeatureConfig : FeatureConfig {
    std::vector<std::pair<std::uint16_t, int>> states;  // (id, weight)
    int tries = 64, spreadX = 7, spreadY = 3, spreadZ = 7;
    int placer = 0, columnMin = 1, columnExtra = 0;
    bool canReplace = false, project = true, needsWater = false;
    std::vector<std::string> whitelist;  // below-block names; empty = any
    std::vector<std::string> blacklist;  // below-block names rejected
};

// Java SeaPickleFeatureConfig / SeagrassFeatureConfig.
struct SeaPickleFeatureConfig : FeatureConfig {
    int count = 0;
    SeaPickleFeatureConfig() = default;
    explicit SeaPickleFeatureConfig(int c) : count(c) {}
};
struct SeagrassFeatureConfig : FeatureConfig {
    int count = 0;
    double tallSeagrassProbability = 0.0;
    SeagrassFeatureConfig() = default;
    SeagrassFeatureConfig(int c, double t)
        : count(c), tallSeagrassProbability(t) {}
};

// Java IcePatchFeatureConfig.
struct IcePatchFeatureConfig : FeatureConfig {
    int radius = 0;
    IcePatchFeatureConfig() = default;
    explicit IcePatchFeatureConfig(int r) : radius(r) {}
};

// Java SingleStateFeatureConfig (IcebergFeature etc.).
struct SingleStateFeatureConfig : FeatureConfig {
    std::uint16_t state = 0;
    SingleStateFeatureConfig() = default;
    explicit SingleStateFeatureConfig(std::uint16_t s) : state(s) {}
};

// Java ForestRockFeatureConfig.
struct ForestRockFeatureConfig : FeatureConfig {
    std::uint16_t state = 0;
    int startRadius = 0;
    ForestRockFeatureConfig() = default;
    ForestRockFeatureConfig(std::uint16_t s, int r)
        : state(s), startRadius(r) {}
};

// Java ProbabilityConfig (BambooFeature).
struct ProbabilityConfig : FeatureConfig {
    float probability = 0.0f;
    ProbabilityConfig() = default;
    explicit ProbabilityConfig(float p) : probability(p) {}
};

// Java FillLayerFeatureConfig.
struct FillLayerFeatureConfig : FeatureConfig {
    int height = 0;
    std::uint16_t state = 0;
    FillLayerFeatureConfig() = default;
    FillLayerFeatureConfig(int h, std::uint16_t s)
        : height(h), state(s) {}
};

// Java HugeMushroomFeatureConfig flattened: kind selects red/brown cap.
struct HugeMushroomFeatureConfig : FeatureConfig {
    int kind = 0;   // 0 = red, 1 = brown
    int capSize = 2;
    HugeMushroomFeatureConfig() = default;
    HugeMushroomFeatureConfig(int k, int s) : kind(k), capSize(s) {}
};

// Java SpringFeatureConfig: fluid block placed in a carved pocket; the
// pocket must have exactly rockCount solid "valid" neighbors and
// holeCount air neighbors among the 5 checked faces.
struct SpringFeatureConfig : FeatureConfig {
    std::uint16_t state = 0;  // water or lava block id
    bool requiresBlockBelow = false;
    int rockCount = 0, holeCount = 0;
    std::vector<std::string> validBlocks;  // block names
    SpringFeatureConfig() = default;
    SpringFeatureConfig(std::uint16_t s, bool req, int rock, int hole,
                        std::vector<std::string> valid)
        : state(s), requiresBlockBelow(req), rockCount(rock),
          holeCount(hole), validBlocks(std::move(valid)) {}
};

// Java SimpleBlockFeatureConfig: place `toPlace` only when below/at/above
// match the given block names.
struct SimpleBlockFeatureConfig : FeatureConfig {
    std::uint16_t toPlace = 0;
    std::vector<std::string> placeOn, placeIn, placeUnder;
    SimpleBlockFeatureConfig() = default;
    SimpleBlockFeatureConfig(std::uint16_t t,
                             std::vector<std::string> on,
                             std::vector<std::string> in,
                             std::vector<std::string> under)
        : toPlace(t), placeOn(std::move(on)), placeIn(std::move(in)),
          placeUnder(std::move(under)) {}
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

// Java net.minecraft.world.gen.feature.TreeFeature (1.15+ placer
// system, simplified to straight trunks + blob/pine foliage).
const Feature* treeFeature();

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

// Java RandomBooleanFeatureConfig — picks one of two configured
// features per call (declared after ConfiguredFeature since it nests
// them).
struct RandomBooleanFeatureConfig : FeatureConfig {
    ConfiguredFeature featureTrue, featureFalse;
};

// Java RandomFeatureConfig / RandomRandomFeatureConfig /
// SimpleRandomFeatureConfig — selector features wrapping configured
// features (chance-ordered, multi-pick, uniform-pick).
struct RandomFeatureConfig : FeatureConfig {
    std::vector<std::pair<float, ConfiguredFeature>> features;
    ConfiguredFeature defaultFeature;
};
struct RandomRandomFeatureConfig : FeatureConfig {
    std::vector<ConfiguredFeature> features;
    int count = 0;
};
struct SimpleRandomFeatureConfig : FeatureConfig {
    std::vector<ConfiguredFeature> features;
};

} // namespace world::gen::feature
