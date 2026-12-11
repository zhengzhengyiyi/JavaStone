// Decorator implementations — ports of
// net.minecraft.world.gen.decorator.* (1.14 snapshot). Each getPositions
// replicates the Java Stream<BlockPos> logic; positions are world coords
// (chunk-local 0..15 offsets added to the chunk origin pos).

#include "world/gen/decorator/Decorator.h"
#include "world/gen/decorator/ConfiguredDecorator.h"
#include "world/Heightmap.h"
#include "util/noise/NoiseSampler.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

namespace world::gen::decorator {
namespace {

using feature::FeatureWorld;
using feature::HeightmapKind;
using Math::BlockPos;

// SimpleDecorator equivalent — positions that don't consult the world.
template <typename DC>
class SimpleDecoratorT : public Decorator<DC> {
protected:
    std::vector<BlockPos> positions(FeatureWorld&, Random& random,
                                    const DC& config,
                                    const BlockPos& pos) const override {
        return simplePositions(random, config, pos);
    }
    virtual std::vector<BlockPos> simplePositions(
        Random& random, const DC& config, const BlockPos& pos) const = 0;
};

int topMotion(FeatureWorld& w, int x, int z) {
    return w.topY(HeightmapKind::MOTION_BLOCKING, x, z);
}
int topOceanFloor(FeatureWorld& w, int x, int z) {
    return w.topY(HeightmapKind::OCEAN_FLOOR_WG, x, z);
}

BlockPos topPos(FeatureWorld& w, HeightmapKind kind, int x, int y, int z) {
    return BlockPos(x, w.topY(kind, x, z), z);
}

// Java Biome.FOLIAGE_NOISE — OctaveSimplexNoiseSampler(Random(2345), 1),
// sampled as noise.sample(x/scale, z/scale) (z,w ignored by the sampler).
const util::noise::OctaveSimplexNoiseSampler& foliageNoise() {
    static Random rng(2345);
    static util::noise::OctaveSimplexNoiseSampler noise(rng, 1);
    return noise;
}
double foliageSample(double x, double z) {
    return foliageNoise().sample(x, z, 0.0, 0.0);
}

// ---- count_heightmap (CountHeightmapDecorator) ----
class CountHeightmapDecorator final
    : public Decorator<CountDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const CountDecoratorConfig& c, const BlockPos& pos) const override {
        std::vector<BlockPos> out;
        out.reserve(c.count);
        for (int i = 0; i < c.count; ++i) {
            const int j = r.nextInt(16);
            const int k = r.nextInt(16);
            out.push_back(topPos(w, HeightmapKind::MOTION_BLOCKING,
                                 pos.getX() + j, pos.getY(), pos.getZ() + k));
        }
        return out;
    }
};

// ---- count_top_solid (CountTopSolidDecorator) ----
class CountTopSolidDecorator final
    : public Decorator<CountDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const CountDecoratorConfig& c, const BlockPos& pos) const override {
        std::vector<BlockPos> out;
        out.reserve(c.count);
        for (int i = 0; i < c.count; ++i) {
            const int j = r.nextInt(16) + pos.getX();
            const int k = r.nextInt(16) + pos.getZ();
            out.emplace_back(j, topOceanFloor(w, j, k), k);
        }
        return out;
    }
};

// ---- count_heightmap_32 (CountHeightmap32Decorator) ----
class CountHeightmap32Decorator final
    : public Decorator<CountDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const CountDecoratorConfig& c, const BlockPos& pos) const override {
        std::vector<BlockPos> out;
        out.reserve(c.count);
        for (int i = 0; i < c.count; ++i) {
            const int j = r.nextInt(16);
            const int k = r.nextInt(16);
            const int l = topMotion(w, pos.getX() + j, pos.getZ() + k) + 32;
            if (l <= 0) continue;
            const int m = r.nextInt(l);
            out.emplace_back(pos.getX() + j, m, pos.getZ() + k);
        }
        return out;
    }
};

// ---- count_heightmap_double (CountHeightmapDoubleDecorator) ----
class CountHeightmapDoubleDecorator final
    : public Decorator<CountDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const CountDecoratorConfig& c, const BlockPos& pos) const override {
        std::vector<BlockPos> out;
        out.reserve(c.count);
        for (int i = 0; i < c.count; ++i) {
            const int j = r.nextInt(16);
            const int k = r.nextInt(16);
            const int l = topMotion(w, pos.getX() + j, pos.getZ() + k) * 2;
            if (l <= 0) continue;
            const int m = r.nextInt(l);
            out.emplace_back(pos.getX() + j, m, pos.getZ() + k);
        }
        return out;
    }
};

// ---- count_height_64 (CountHeight64Decorator) ----
class CountHeight64Decorator final
    : public SimpleDecoratorT<CountDecoratorConfig> {
    std::vector<BlockPos> simplePositions(Random& r, const CountDecoratorConfig& c,
                                          const BlockPos& pos) const override {
        std::vector<BlockPos> out;
        out.reserve(c.count);
        for (int i = 0; i < c.count; ++i) {
            const int j = r.nextInt(16);
            const int l = r.nextInt(16);
            out.emplace_back(pos.getX() + j, 64, pos.getZ() + l);
        }
        return out;
    }
};

// ---- noise_heightmap_32 / noise_heightmap_double ----
// Shared helper: noiseLevel picks belowNoise/aboveNoise count, then
// positions are chosen with either +32-biased or *2-biased Y range.
template <bool DOUBLE_Y>
class NoiseHeightmapDecoratorT final
    : public Decorator<NoiseHeightmapDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const NoiseHeightmapDecoratorConfig& c, const BlockPos& pos) const override {
        const double d = foliageSample(
            static_cast<double>(pos.getX()) / 200.0,
            static_cast<double>(pos.getZ()) / 200.0);
        const int count = d < c.noiseLevel ? c.belowNoise : c.aboveNoise;
        std::vector<BlockPos> out;
        out.reserve(count);
        for (int i = 0; i < count; ++i) {
            const int j = r.nextInt(16);
            const int k = r.nextInt(16);
            const int top = topMotion(w, pos.getX() + j, pos.getZ() + k);
            const int l = DOUBLE_Y ? top * 2 : top + 32;
            if (l <= 0) continue;
            const int m = r.nextInt(l);
            out.emplace_back(pos.getX() + j, m, pos.getZ() + k);
        }
        return out;
    }
};

// ---- nope (NopeDecorator) ----
class NopeDecorator final : public SimpleDecoratorT<NopeDecoratorConfig> {
    std::vector<BlockPos> simplePositions(Random&, const NopeDecoratorConfig&,
                                          const BlockPos& pos) const override {
        return {pos};
    }
};

// ---- top_solid_heightmap (HeightmapDecorator) ----
class HeightmapDecoratorImpl final : public Decorator<NopeDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const NopeDecoratorConfig&, const BlockPos& pos) const override {
        const int i = r.nextInt(16);
        const int j = r.nextInt(16);
        const int k = topOceanFloor(w, pos.getX() + i, pos.getZ() + j);
        return {BlockPos(pos.getX() + i, k, pos.getZ() + j)};
    }
};

// ---- chance_heightmap / chance_heightmap_double (ChanceHeightmap*) ----
// class_3267 = ChanceConfig. Both variants draw nextInt(16) twice for
// the x/z offsets; the double variant then picks a random Y below twice
// the motion-blocking top.
template <bool DOUBLE_Y>
class ChanceHeightmapDecoratorT final : public Decorator<ChanceConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const ChanceConfig& c, const BlockPos& pos) const override {
        if (r.nextFloat() >= 1.0f / static_cast<float>(c.chance))
            return {};
        const int i = r.nextInt(16);
        const int j = r.nextInt(16);
        if (!DOUBLE_Y) {
            return {topPos(w, HeightmapKind::MOTION_BLOCKING,
                           pos.getX() + i, pos.getY(), pos.getZ() + j)};
        }
        const int l = topMotion(w, pos.getX() + i, pos.getZ() + j) * 2;
        if (l <= 0) return {};
        const int m = r.nextInt(l);
        return {BlockPos(pos.getX() + i, m, pos.getZ() + j)};
    }
};

// ---- chance_passthrough (ChancePassthroughDecorator) ----
class ChancePassthroughDecorator final : public SimpleDecoratorT<ChanceConfig> {
    std::vector<BlockPos> simplePositions(Random& r, const ChanceConfig& c,
                                          const BlockPos& pos) const override {
        if (r.nextFloat() < 1.0f / static_cast<float>(c.chance))
            return {pos};
        return {};
    }
};

// ---- chance_top_solid_heightmap (ChanceTopSolidHeightmapDecorator) ----
class ChanceTopSolidHeightmapDecorator final : public Decorator<ChanceConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const ChanceConfig& c, const BlockPos& pos) const override {
        if (r.nextFloat() >= 1.0f / static_cast<float>(c.chance))
            return {};
        const int i = r.nextInt(16);
        const int j = r.nextInt(16);
        const int k = topOceanFloor(w, pos.getX() + i, pos.getZ() + j);
        return {BlockPos(pos.getX() + i, k, pos.getZ() + j)};
    }
};

// ---- count_extra_heightmap (CountExtraHeightmapDecorator) ----
class CountExtraHeightmapDecorator final
    : public Decorator<CountExtraChanceDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const CountExtraChanceDecoratorConfig& c,
        const BlockPos& pos) const override {
        int count = c.count;
        if (r.nextFloat() < c.extraChance) count += c.extraCount;
        std::vector<BlockPos> out;
        out.reserve(count);
        for (int i = 0; i < count; ++i) {
            const int j = r.nextInt(16);
            const int k = r.nextInt(16);
            out.push_back(topPos(w, HeightmapKind::MOTION_BLOCKING,
                                 pos.getX() + j, pos.getY(), pos.getZ() + k));
        }
        return out;
    }
};

// ---- count_range / count_biased_range / count_very_biased_range /
//      random_count_range (RangeDecoratorConfig family) ----
template <int MODE>
class RangeDecoratorT final : public SimpleDecoratorT<RangeDecoratorConfig> {
    std::vector<BlockPos> simplePositions(Random& r,
        const RangeDecoratorConfig& c, const BlockPos& pos) const override {
        int count = c.count;
        if (MODE == 3) count = r.nextInt(std::max(c.count, 1));
        std::vector<BlockPos> out;
        out.reserve(count);
        for (int i = 0; i < count; ++i) {
            const int j = r.nextInt(16);
            int y;
            if (MODE == 0) {
                y = r.nextInt(c.maximum - c.topOffset) + c.bottomOffset;
            } else if (MODE == 1) {
                y = r.nextInt(r.nextInt(c.maximum - c.topOffset) + c.bottomOffset);
            } else if (MODE == 2) {
                // CountVeryBiasedRange: x and z swap roles of j/l.
                const int k = r.nextInt(16);
                const int l = r.nextInt(r.nextInt(r.nextInt(c.maximum - c.topOffset)
                                                 + c.bottomOffset) + c.bottomOffset);
                out.emplace_back(pos.getX() + j, l, pos.getZ() + k);
                continue;
            } else {
                y = r.nextInt(c.maximum - c.topOffset) + c.bottomOffset;
            }
            const int l = r.nextInt(16);
            out.emplace_back(pos.getX() + j, y, pos.getZ() + l);
        }
        return out;
    }
};

// ---- chance_range (ChanceRangeDecorator) ----
class ChanceRangeDecoratorImpl final
    : public SimpleDecoratorT<ChanceRangeDecoratorConfig> {
    std::vector<BlockPos> simplePositions(Random& r,
        const ChanceRangeDecoratorConfig& c, const BlockPos& pos) const override {
        if (r.nextFloat() >= c.chance) return {};
        const int i = r.nextInt(16);
        const int j = r.nextInt(c.top - c.topOffset) + c.bottomOffset;
        const int k = r.nextInt(16);
        return {BlockPos(pos.getX() + i, j, pos.getZ() + k)};
    }
};

// ---- count_chance_heightmap / _double (CountChanceHeightmap*) ----
template <bool DOUBLE_Y>
class CountChanceHeightmapDecoratorT final
    : public Decorator<CountChanceDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const CountChanceDecoratorConfig& c, const BlockPos& pos) const override {
        std::vector<BlockPos> out;
        out.reserve(c.count);
        for (int i = 0; i < c.count; ++i) {
            if (r.nextFloat() >= c.chance) continue;
            const int j = r.nextInt(16);
            if (!DOUBLE_Y) {
                const int k = r.nextInt(16);
                out.push_back(topPos(w, HeightmapKind::MOTION_BLOCKING,
                                     pos.getX() + j, pos.getY(), pos.getZ() + k));
            } else {
                const int k = r.nextInt(16);
                const int l = topMotion(w, pos.getX() + j, pos.getZ() + k) * 2;
                if (l <= 0) continue;
                const int m = r.nextInt(l);
                out.emplace_back(pos.getX() + j, m, pos.getZ() + k);
            }
        }
        return out;
    }
};

// ---- count_depth_average (CountDepthAverageDecorator) ----
class CountDepthAverageDecorator final
    : public SimpleDecoratorT<CountDepthDecoratorConfig> {
    std::vector<BlockPos> simplePositions(Random& r,
        const CountDepthDecoratorConfig& c, const BlockPos& pos) const override {
        std::vector<BlockPos> out;
        out.reserve(c.count);
        for (int k = 0; k < c.count; ++k) {
            const int l = r.nextInt(16);
            const int m = r.nextInt(c.spread) + r.nextInt(c.spread)
                        - c.spread + c.baseline;
            const int n = r.nextInt(16);
            out.emplace_back(pos.getX() + l, m, pos.getZ() + n);
        }
        return out;
    }
};

// ---- top_solid_heightmap_range (HeightmapRangeDecorator) ----
class HeightmapRangeDecoratorImpl final
    : public Decorator<HeightmapRangeDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const HeightmapRangeDecoratorConfig& c, const BlockPos& pos) const override {
        const int count = r.nextInt(c.max - c.min) + c.min;
        std::vector<BlockPos> out;
        out.reserve(count);
        for (int i = 0; i < count; ++i) {
            const int j = r.nextInt(16);
            const int k = r.nextInt(16);
            const int l = topOceanFloor(w, pos.getX() + j, pos.getZ() + k);
            out.emplace_back(pos.getX() + j, l, pos.getZ() + k);
        }
        return out;
    }
};

// ---- top_solid_heightmap_noise_biased (HeightmapNoiseBiasedDecorator) ----
class HeightmapNoiseBiasedDecoratorImpl final
    : public Decorator<TopSolidHeightmapNoiseBiasedDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const TopSolidHeightmapNoiseBiasedDecoratorConfig& c,
        const BlockPos& pos) const override {
        const double d = foliageSample(
            static_cast<double>(pos.getX()) / c.noiseFactor,
            static_cast<double>(pos.getZ()) / c.noiseFactor);
        const int count = static_cast<int>(std::ceil(
            (d + c.noiseOffset) * static_cast<double>(c.noiseToCountRatio)));
        std::vector<BlockPos> out;
        out.reserve(count > 0 ? count : 0);
        for (int i = 0; i < count; ++i) {
            const int j = r.nextInt(16);
            const int k = r.nextInt(16);
            const int l = w.topY(c.heightmap, pos.getX() + j, pos.getZ() + k);
            out.emplace_back(pos.getX() + j, l, pos.getZ() + k);
        }
        return out;
    }
};

// ---- carving_mask (CarvingMaskDecorator) ----
// Requires the chunk's carver bitmask, which the feature volume does not
// retain — always produces no positions (same net effect as a mask full
// of zeros for the features that use it).
class CarvingMaskDecoratorImpl final
    : public Decorator<CarvingMaskDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld&, Random&,
        const CarvingMaskDecoratorConfig&, const BlockPos&) const override {
        return {};
    }
};

// ---- forest_rock (ForestRockDecorator) ----
class ForestRockDecoratorImpl final
    : public Decorator<CountDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const CountDecoratorConfig& c, const BlockPos& pos) const override {
        const int count = r.nextInt(c.count);
        std::vector<BlockPos> out;
        out.reserve(count);
        for (int i = 0; i < count; ++i) {
            const int j = r.nextInt(16);
            const int k = r.nextInt(16);
            out.push_back(topPos(w, HeightmapKind::MOTION_BLOCKING,
                                 pos.getX() + j, pos.getY(), pos.getZ() + k));
        }
        return out;
    }
};

// ---- hell_fire (HellFireDecorator) ----
class HellFireDecoratorImpl final
    : public SimpleDecoratorT<CountDecoratorConfig> {
    std::vector<BlockPos> simplePositions(Random& r,
        const CountDecoratorConfig& c, const BlockPos& pos) const override {
        std::vector<BlockPos> out;
        const int count = r.nextInt(r.nextInt(c.count) + 1) + 1;
        out.reserve(count);
        for (int i = 0; i < count; ++i) {
            const int j = r.nextInt(16);
            const int k = r.nextInt(120) + 4;
            const int l = r.nextInt(16);
            out.emplace_back(pos.getX() + j, k, pos.getZ() + l);
        }
        return out;
    }
};

// ---- magma (MagmaDecorator) ----
class MagmaDecoratorImpl final : public Decorator<CountDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const CountDecoratorConfig& c, const BlockPos& pos) const override {
        const int seaMid = w.seaLevel() / 2 + 1;
        std::vector<BlockPos> out;
        out.reserve(c.count);
        for (int j = 0; j < c.count; ++j) {
            const int k = r.nextInt(16);
            const int l = seaMid - 5 + r.nextInt(10);
            const int m = r.nextInt(16);
            out.emplace_back(pos.getX() + k, l, pos.getZ() + m);
        }
        return out;
    }
};

// ---- emerald_ore (EmeraldOreDecorator) ----
class EmeraldOreDecoratorImpl final : public SimpleDecoratorT<NopeDecoratorConfig> {
    std::vector<BlockPos> simplePositions(Random& r, const NopeDecoratorConfig&,
                                          const BlockPos& pos) const override {
        const int count = 3 + r.nextInt(6);
        std::vector<BlockPos> out;
        out.reserve(count);
        for (int i = 0; i < count; ++i) {
            const int j = r.nextInt(16);
            const int k = r.nextInt(28) + 4;
            const int l = r.nextInt(16);
            out.emplace_back(pos.getX() + j, k, pos.getZ() + l);
        }
        return out;
    }
};

// ---- lava_lake / water_lake (ChanceDecoratorConfig) ----
template <bool IS_LAVA>
class LakeDecoratorT final : public Decorator<ChanceDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const ChanceDecoratorConfig& c, const BlockPos& pos) const override {
        if (IS_LAVA) {
            if (r.nextInt(static_cast<int>(c.chance / 10)) != 0) return {};
            const int i = r.nextInt(16);
            const int j = r.nextInt(r.nextInt(w.maxY() - 8) + 8);
            const int k = r.nextInt(16);
            if (j < w.seaLevel() || r.nextInt(static_cast<int>(c.chance / 8)) == 0)
                return {BlockPos(pos.getX() + i, j, pos.getZ() + k)};
            return {};
        }
        if (r.nextInt(c.chance) != 0) return {};
        const int i = r.nextInt(16);
        const int j = r.nextInt(w.maxY());
        const int k = r.nextInt(16);
        return {BlockPos(pos.getX() + i, j, pos.getZ() + k)};
    }
};

// ---- dungeons (DungeonsDecorator) ----
class DungeonsDecoratorImpl final : public Decorator<DungeonDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const DungeonDecoratorConfig& c, const BlockPos& pos) const override {
        std::vector<BlockPos> out;
        out.reserve(c.chance);
        for (int i = 0; i < c.chance; ++i) {
            const int j = r.nextInt(16);
            const int k = r.nextInt(w.maxY());
            const int l = r.nextInt(16);
            out.emplace_back(pos.getX() + j, k, pos.getZ() + l);
        }
        return out;
    }
};

// ---- dark_oak_tree (DarkOakTreeDecorator) ----
class DarkOakTreeDecoratorImpl final : public Decorator<NopeDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const NopeDecoratorConfig&, const BlockPos& pos) const override {
        std::vector<BlockPos> out;
        out.reserve(16);
        for (int i = 0; i < 16; ++i) {
            const int j = i / 4;
            const int k = i % 4;
            const int l = j * 4 + 1 + r.nextInt(3);
            const int m = k * 4 + 1 + r.nextInt(3);
            out.push_back(topPos(w, HeightmapKind::MOTION_BLOCKING,
                                 pos.getX() + l, pos.getY(), pos.getZ() + m));
        }
        return out;
    }
};

// ---- top_layer_modification (TopLayerModificationDecorator) ----
// Java's decorator for freeze_top_layer: one position per chunk column.
class TopLayerModificationDecoratorImpl final
    : public Decorator<NopeDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld&,
        Random&, const NopeDecoratorConfig&, const BlockPos& pos) const
        override {
        std::vector<BlockPos> out;
        out.reserve(256);
        for (int i = 0; i < 16; ++i)
            for (int j = 0; j < 16; ++j)
                out.emplace_back(pos.getX() + i, pos.getY(), pos.getZ() + j);
        return out;
    }
};

// ---- end_island (EndIslandDecorator) ----
class EndIslandDecoratorImpl final : public SimpleDecoratorT<NopeDecoratorConfig> {
    std::vector<BlockPos> simplePositions(Random& r, const NopeDecoratorConfig&,
                                          const BlockPos& pos) const override {
        std::vector<BlockPos> out;
        if (r.nextInt(14) == 0) {
            out.emplace_back(pos.getX() + r.nextInt(16),
                             55 + r.nextInt(16), pos.getZ() + r.nextInt(16));
            if (r.nextInt(4) == 0) {
                out.emplace_back(pos.getX() + r.nextInt(16),
                                 55 + r.nextInt(16), pos.getZ() + r.nextInt(16));
            }
        }
        return out;
    }
};

// ---- chorus_plant (ChorusPlantDecorator) ----
class ChorusPlantDecoratorImpl final : public Decorator<NopeDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const NopeDecoratorConfig&, const BlockPos& pos) const override {
        const int count = r.nextInt(5);
        std::vector<BlockPos> out;
        for (int i = 0; i < count; ++i) {
            const int j = r.nextInt(16);
            const int k = r.nextInt(16);
            const int l = topMotion(w, pos.getX() + j, pos.getZ() + k);
            if (l > 0)
                out.emplace_back(pos.getX() + j, l - 1, pos.getZ() + k);
        }
        return out;
    }
};

// ---- end_gateway (EndGatewayDecorator) ----
class EndGatewayDecoratorImpl final : public Decorator<NopeDecoratorConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const NopeDecoratorConfig&, const BlockPos& pos) const override {
        if (r.nextInt(700) != 0) return {};
        const int i = r.nextInt(16);
        const int j = r.nextInt(16);
        const int k = topMotion(w, pos.getX() + i, pos.getZ() + j);
        if (k <= 0) return {};
        const int l = k + 3 + r.nextInt(7);
        return {BlockPos(pos.getX() + i, l, pos.getZ() + j)};
    }
};

// ---- iceberg (IcebergDecorator, class_3267) ----
class IcebergDecoratorImpl final : public Decorator<ChanceConfig> {
    std::vector<BlockPos> positions(FeatureWorld& w, Random& r,
        const ChanceConfig& c, const BlockPos& pos) const override {
        if (r.nextFloat() >= 1.0f / static_cast<float>(c.chance))
            return {};
        const int i = r.nextInt(8) + 4;
        const int j = r.nextInt(8) + 4;
        return {topPos(w, HeightmapKind::MOTION_BLOCKING,
                       pos.getX() + i, pos.getY(), pos.getZ() + j)};
    }
};

// ---- light_gem_chance (LightGemChanceDecorator) ----
class LightGemChanceDecoratorImpl final : public SimpleDecoratorT<CountDecoratorConfig> {
    std::vector<BlockPos> simplePositions(Random& r,
        const CountDecoratorConfig& c, const BlockPos& pos) const override {
        const int count = r.nextInt(r.nextInt(c.count) + 1);
        std::vector<BlockPos> out;
        out.reserve(count);
        for (int i = 0; i < count; ++i) {
            const int j = r.nextInt(16);
            const int k = r.nextInt(120) + 4;
            const int l = r.nextInt(16);
            out.emplace_back(pos.getX() + j, k, pos.getZ() + l);
        }
        return out;
    }
};

// ---- Registry ----
using Factory = std::unique_ptr<DecoratorBase> (*)();

#define REG(name_, cls_) \
    {name_, [] { return std::unique_ptr<DecoratorBase>(new cls_()); }}

const std::map<std::string, Factory>& registry() {
    static const std::map<std::string, Factory> kRegistry = {
        REG("count_heightmap", CountHeightmapDecorator),
        REG("count_top_solid", CountTopSolidDecorator),
        REG("count_heightmap_32", CountHeightmap32Decorator),
        REG("count_heightmap_double", CountHeightmapDoubleDecorator),
        REG("count_height_64", CountHeight64Decorator),
        REG("noise_heightmap_32", NoiseHeightmapDecoratorT<false>),
        REG("noise_heightmap_double", NoiseHeightmapDecoratorT<true>),
        REG("nope", NopeDecorator),
        REG("chance_heightmap", ChanceHeightmapDecoratorT<false>),
        REG("chance_heightmap_double", ChanceHeightmapDecoratorT<true>),
        REG("chance_passthrough", ChancePassthroughDecorator),
        REG("chance_top_solid_heightmap", ChanceTopSolidHeightmapDecorator),
        REG("count_extra_heightmap", CountExtraHeightmapDecorator),
        REG("count_range", RangeDecoratorT<0>),
        REG("count_biased_range", RangeDecoratorT<1>),
        REG("count_very_biased_range", RangeDecoratorT<2>),
        REG("random_count_range", RangeDecoratorT<3>),
        REG("chance_range", ChanceRangeDecoratorImpl),
        REG("count_chance_heightmap", CountChanceHeightmapDecoratorT<false>),
        REG("count_chance_heightmap_double", CountChanceHeightmapDecoratorT<true>),
        REG("count_depth_average", CountDepthAverageDecorator),
        REG("top_solid_heightmap", HeightmapDecoratorImpl),
        REG("top_solid_heightmap_range", HeightmapRangeDecoratorImpl),
        REG("top_solid_heightmap_noise_biased", HeightmapNoiseBiasedDecoratorImpl),
        REG("carving_mask", CarvingMaskDecoratorImpl),
        REG("forest_rock", ForestRockDecoratorImpl),
        REG("hell_fire", HellFireDecoratorImpl),
        REG("magma", MagmaDecoratorImpl),
        REG("emerald_ore", EmeraldOreDecoratorImpl),
        REG("lava_lake", LakeDecoratorT<true>),
        REG("water_lake", LakeDecoratorT<false>),
        REG("dungeons", DungeonsDecoratorImpl),
        REG("dark_oak_tree", DarkOakTreeDecoratorImpl),
        REG("top_layer_modification", TopLayerModificationDecoratorImpl),
        REG("end_island", EndIslandDecoratorImpl),
        REG("chorus_plant", ChorusPlantDecoratorImpl),
        REG("end_gateway", EndGatewayDecoratorImpl),
        REG("iceberg", IcebergDecoratorImpl),
        REG("light_gem_chance", LightGemChanceDecoratorImpl),
    };
    return kRegistry;
}

const std::map<std::string, std::unique_ptr<DecoratorBase>>& instances() {
    static std::map<std::string, std::unique_ptr<DecoratorBase>> kInstances = [] {
        std::map<std::string, std::unique_ptr<DecoratorBase>> m;
        for (const auto& [name, factory] : registry()) m[name] = factory();
        return m;
    }();
    return kInstances;
}

} // namespace

// Null decorator for unknown registry names — produces no positions.
class NullDecorator final : public DecoratorBase {
    std::vector<Math::BlockPos> getPositions(
        feature::FeatureWorld&, Random&, const DecoratorConfig&,
        const Math::BlockPos&) const override { return {}; }
};
const NullDecorator kNullDecorator;

const DecoratorBase& decoratorByName(const std::string& name) {
    const auto& m = instances();
    const auto it = m.find(name);
    return it == m.end()
        ? static_cast<const DecoratorBase&>(kNullDecorator)
        : *it->second;
}

ConfiguredDecorator configuredDecorator(
    const std::string& name, std::shared_ptr<const DecoratorConfig> config) {
    const auto& m = instances();
    const auto it = m.find(name);
    return {it == m.end() ? &kNullDecorator : it->second.get(),
            std::move(config)};
}

} // namespace world::gen::decorator
