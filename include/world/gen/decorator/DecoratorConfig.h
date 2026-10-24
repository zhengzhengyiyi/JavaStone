#pragma once

#include <memory>

// Forward declarations
// template<typename T> class Dynamic; // Commented out - not implemented yet

namespace world {
namespace gen {
namespace decorator {

/**
 * DecoratorConfig is the base interface for all decorator configuration classes.
 * This mirrors the Java DecoratorConfig interface from Minecraft.
 */
class DecoratorConfig {
public:
    virtual ~DecoratorConfig() = default;

    // Serialize method - placeholder for now
    // virtual std::shared_ptr<Dynamic<T>> serialize(DynamicOps<T>* ops) = 0;
};

/**
 * NopeDecoratorConfig is a simple empty config used as default.
 */
class NopeDecoratorConfig : public DecoratorConfig {
public:
    static NopeDecoratorConfig* DEFAULT;

    NopeDecoratorConfig() = default;
};

/**
 * CountDecoratorConfig holds a simple count value.
 */
class CountDecoratorConfig : public DecoratorConfig {
public:
    int count;

    CountDecoratorConfig(int count) : count(count) {}
};

/**
 * RangeDecoratorConfig holds count and range parameters.
 */
class RangeDecoratorConfig : public DecoratorConfig {
public:
    int count;
    int bottomOffset;
    int topOffset;
    int maximum;

    RangeDecoratorConfig(int count, int bottomOffset, int topOffset, int maximum)
        : count(count)
        , bottomOffset(bottomOffset)
        , topOffset(topOffset)
        , maximum(maximum) {}
};

/**
 * ChanceDecoratorConfig holds a chance probability.
 */
class ChanceDecoratorConfig : public DecoratorConfig {
public:
    float chance;

    ChanceDecoratorConfig(float chance) : chance(chance) {}
};

/**
 * ChanceRangeDecoratorConfig for chance-based range decoration.
 */
class ChanceRangeDecoratorConfig : public DecoratorConfig {
public:
    float chance;
    int bottomOffset;
    int topOffset;

    ChanceRangeDecoratorConfig(float chance, int bottomOffset, int topOffset)
        : chance(chance)
        , bottomOffset(bottomOffset)
        , topOffset(topOffset) {}
};

/**
 * CountChanceDecoratorConfig combines count and chance.
 */
class CountChanceDecoratorConfig : public DecoratorConfig {
public:
    int count;
    float chance;

    CountChanceDecoratorConfig(int count, float chance)
        : count(count)
        , chance(chance) {}
};

/**
 * CountExtraChanceDecoratorConfig for extra count with chance.
 */
class CountExtraChanceDecoratorConfig : public DecoratorConfig {
public:
    int count;
    float extraChance;

    CountExtraChanceDecoratorConfig(int count, float extraChance)
        : count(count)
        , extraChance(extraChance) {}
};

/**
 * CountDepthDecoratorConfig for depth-based decoration.
 */
class CountDepthDecoratorConfig : public DecoratorConfig {
public:
    int count;
    int baseline;
    int spread;

    CountDepthDecoratorConfig(int count, int baseline, int spread)
        : count(count)
        , baseline(baseline)
        , spread(spread) {}
};

/**
 * HeightmapRangeDecoratorConfig for heightmap-based range decoration.
 */
class HeightmapRangeDecoratorConfig : public DecoratorConfig {
public:
    int minOffset;
    int maxOffset;
    int targetHeightLimit;

    HeightmapRangeDecoratorConfig(int minOffset, int maxOffset, int targetHeightLimit)
        : minOffset(minOffset)
        , maxOffset(maxOffset)
        , targetHeightLimit(targetHeightLimit) {}
};

/**
 * NoiseHeightmapDecoratorConfig for noise-based heightmap decoration.
 */
class NoiseHeightmapDecoratorConfig : public DecoratorConfig {
public:
    float noiseToCountRatio;
    float noiseFactor;
    double noiseOffset;

    NoiseHeightmapDecoratorConfig(float noiseToCountRatio, float noiseFactor, double noiseOffset)
        : noiseToCountRatio(noiseToCountRatio)
        , noiseFactor(noiseFactor)
        , noiseOffset(noiseOffset) {}
};

/**
 * CarvingMaskDecoratorConfig for carving mask decoration.
 */
class CarvingMaskDecoratorConfig : public DecoratorConfig {
public:
    float probability;

    CarvingMaskDecoratorConfig(float probability) : probability(probability) {}
};

/**
 * DungeonDecoratorConfig for dungeon decoration.
 */
class DungeonDecoratorConfig : public DecoratorConfig {
public:
    int count;

    DungeonDecoratorConfig(int count) : count(count) {}
};

} // namespace decorator
} // namespace gen
} // namespace world
