#pragma once

// DecoratorConfig classes — field-for-field ports of
// net.minecraft.world.gen.decorator.*Config (1.14 snapshot).

#include "world/gen/feature/Feature.h"  // CarverStep

#include <memory>

namespace world::gen::decorator {

class DecoratorConfig {
public:
    virtual ~DecoratorConfig() = default;
};

struct NopeDecoratorConfig : DecoratorConfig {};

// Java DecoratorConfig.DEFAULT equivalent.
inline const NopeDecoratorConfig& decoratorConfigDefault() {
    static const NopeDecoratorConfig kDefault;
    return kDefault;
}

struct CountDecoratorConfig : DecoratorConfig {
    int count;
    explicit CountDecoratorConfig(int c) : count(c) {}
};

struct RangeDecoratorConfig : DecoratorConfig {
    int count;
    int bottomOffset;
    int topOffset;
    int maximum;
    RangeDecoratorConfig(int c, int b, int t, int m)
        : count(c), bottomOffset(b), topOffset(t), maximum(m) {}
};

struct ChanceDecoratorConfig : DecoratorConfig {
    int chance;  // Java: int — used as nextInt(chance) divisor
    explicit ChanceDecoratorConfig(int c) : chance(c) {}
};

struct ChanceRangeDecoratorConfig : DecoratorConfig {
    float chance;
    int bottomOffset;
    int topOffset;
    int top;
    ChanceRangeDecoratorConfig(float c, int b, int t, int top_)
        : chance(c), bottomOffset(b), topOffset(t), top(top_) {}
};

struct CountChanceDecoratorConfig : DecoratorConfig {
    int count;
    float chance;
    CountChanceDecoratorConfig(int c, float ch) : count(c), chance(ch) {}
};

struct CountExtraChanceDecoratorConfig : DecoratorConfig {
    int count;
    float extraChance;
    int extraCount;
    CountExtraChanceDecoratorConfig(int c, float ec, int ex)
        : count(c), extraChance(ec), extraCount(ex) {}
};

struct CountDepthDecoratorConfig : DecoratorConfig {
    int count;
    int baseline;
    int spread;
    CountDepthDecoratorConfig(int c, int b, int s)
        : count(c), baseline(b), spread(s) {}
};

struct HeightmapRangeDecoratorConfig : DecoratorConfig {
    int min;
    int max;
    HeightmapRangeDecoratorConfig(int mn, int mx) : min(mn), max(mx) {}
};

struct TopSolidHeightmapNoiseBiasedDecoratorConfig : DecoratorConfig {
    int noiseToCountRatio;
    double noiseFactor;
    double noiseOffset;
    feature::HeightmapKind heightmap;
    TopSolidHeightmapNoiseBiasedDecoratorConfig(
        int ratio, double factor, double offset, feature::HeightmapKind hm)
        : noiseToCountRatio(ratio), noiseFactor(factor),
          noiseOffset(offset), heightmap(hm) {}
};

struct NoiseHeightmapDecoratorConfig : DecoratorConfig {
    double noiseLevel;
    int belowNoise;
    int aboveNoise;
    NoiseHeightmapDecoratorConfig(double level, int below, int above)
        : noiseLevel(level), belowNoise(below), aboveNoise(above) {}
};

struct CarvingMaskDecoratorConfig : DecoratorConfig {
    feature::CarverStep step;
    float probability;
    CarvingMaskDecoratorConfig(feature::CarverStep s, float p)
        : step(s), probability(p) {}
};

struct DungeonDecoratorConfig : DecoratorConfig {
    int chance;
    explicit DungeonDecoratorConfig(int c) : chance(c) {}
};

// Java class_3267 (yarn ChanceConfig): `chance` is an integer divisor —
// features place with probability 1.0f / chance.
struct ChanceConfig : DecoratorConfig {
    int chance;
    explicit ChanceConfig(int c) : chance(c) {}
};

} // namespace world::gen::decorator
