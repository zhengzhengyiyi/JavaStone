// Port of net.minecraft.world.gen.feature.TreeFeature (1.15+ placer
// system) reduced to the pieces the overworld biomes use: a
// StraightTrunkPlacer vertical trunk plus BlobFoliagePlacer (oak/birch),
// SpruceFoliagePlacer or PineFoliagePlacer (taiga/mountains).
// TreeFeatureConfig carries the flattened placer parameters;
// TwoLayersFeatureSize clips the canopy scan. Leaf distance-property
// propagation and TreeDecorators are not modeled — leaves are placed
// as their default state.

#include "world/gen/feature/Feature.h"

#include "block/Blocks.h"
#include "util/Random.h"
#include "util/math/BlockPos.h"

#include <algorithm>
#include <string>

namespace world::gen::feature {
namespace {

using Math::BlockPos;

bool isAirId(std::uint16_t id) {
    if (id == 0) return true;
    const auto& name = block::Blocks::fromRawId(id).name;
    return name == "minecraft:air" || name == "minecraft:cave_air" ||
           name == "minecraft:void_air";
}

bool isLeavesId(std::uint16_t id) {
    return id != 0 &&
           block::Blocks::fromRawId(id).name.find("_leaves") !=
               std::string::npos;
}

// Java TreeFeature.canReplace: air, leaves, replaceable plants, water.
bool canReplace(const FeatureWorld& world, int x, int y, int z) {
    const std::uint16_t id = world.getBlock(x, y, z);
    if (isAirId(id) || isLeavesId(id)) return true;
    const auto& b = block::Blocks::fromRawId(id);
    if (id != 0 && b.fluid && b.name == "minecraft:water") return true;
    // REPLACEABLE_PLANT material: non-solid, non-fluid decor blocks.
    return id != 0 && !b.solid && !b.fluid;
}

// Java isDirtOrGrass: Feature.isSoil + farmland.
bool isSoilOrFarm(const FeatureWorld& world, int x, int y, int z) {
    const std::uint16_t id = world.getBlock(x, y, z);
    if (id == 0) return false;
    const auto& name = block::Blocks::fromRawId(id).name;
    return name == "minecraft:dirt" || name == "minecraft:grass_block" ||
           name == "minecraft:podzol" || name == "minecraft:mycelium" ||
           name == "minecraft:coarse_dirt" || name == "minecraft:farmland";
}

// Java TrunkPlacer.method_27400: grass/mycelium (or non-soil) under the
// trunk becomes plain dirt.
void placeDirtPad(FeatureWorld& world, int x, int y, int z) {
    const std::uint16_t id = world.getBlock(x, y, z);
    if (id == 0) {
        world.setBlock(x, y, z, static_cast<std::uint16_t>(block::Blocks::stateId("minecraft:dirt", {})));
        return;
    }
    const auto& name = block::Blocks::fromRawId(id).name;
    const bool soil = name == "minecraft:dirt" || name == "minecraft:podzol" ||
                      name == "minecraft:coarse_dirt";
    if (!soil)
        world.setBlock(x, y, z, static_cast<std::uint16_t>(block::Blocks::stateId("minecraft:dirt", {})));
}

// Shared SpruceFoliagePlacer/PineFoliagePlacer layer: a filled square of
// half-size `half` centered on (cx, y, cz) with the four corner cells
// trimmed when half > 0 (isInvalidForLeaves: |dx|==half && |dz|==half).
void placeConiferLayer(FeatureWorld& world, int cx, int y, int cz,
                       int half, std::uint16_t leaves) {
    for (int dx = -half; dx <= half; ++dx) {
        for (int dz = -half; dz <= half; ++dz) {
            if (half > 0 && std::abs(dx) == half && std::abs(dz) == half)
                continue;
            if (canReplace(world, cx + dx, y, cz + dz))
                world.setBlock(cx + dx, y, cz + dz, leaves);
        }
    }
}

class TreeFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random, const BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& cfg = static_cast<const TreeFeatureConfig&>(config);
        const int x = pos.getX();
        const int z = pos.getZ();

        // Java TreeFeature.generate: snap to the configured heightmap
        // and refuse when water is deeper than maxWaterDepth.
        const int oceanFloor = world.topY(HeightmapKind::OCEAN_FLOOR_WG, x, z);
        const int surface = world.topY(HeightmapKind::WORLD_SURFACE_WG, x, z);
        if (surface - oceanFloor > cfg.maxWaterDepth) return false;
        const int baseY = oceanFloor;

        const int trunkHeight = cfg.baseHeight + random.nextInt(cfg.randA + 1) +
                                random.nextInt(cfg.randB + 1);

        // Per-kind foliage parameters (Java foliagePlacer.getHeight +
        // getRadius + offset draws).
        int foliageHeight = 0, radiusParam = 0, offsetParam = 0;
        if (cfg.kind == 0) {
            foliageHeight = cfg.foliageHeight;
            radiusParam = cfg.radius + random.nextInt(cfg.radiusRand + 1);
            offsetParam = cfg.offset + random.nextInt(cfg.offsetRand + 1);
        } else if (cfg.kind == 1) {
            // SpruceFoliagePlacer.getHeight: max(4, trunkHeight -
            // trunk_height - rand(random_trunk_height + 1)).
            foliageHeight = std::max(
                4, trunkHeight - cfg.dynFoliageA -
                       random.nextInt(cfg.dynFoliageB + 1));
            radiusParam = cfg.radius + random.nextInt(cfg.radiusRand + 1);
            offsetParam = cfg.offset + random.nextInt(cfg.offsetRand + 1);
        } else {
            // PineFoliagePlacer.getHeight: height + rand(random_height+1);
            // getRadius adds rand(trunkHeight - foliageHeight + 1).
            foliageHeight = cfg.dynFoliageA +
                            random.nextInt(cfg.dynFoliageB + 1);
            const int belowTop = trunkHeight - foliageHeight;
            radiusParam = cfg.radius + random.nextInt(cfg.radiusRand + 1) +
                          random.nextInt(belowTop + 1);
            offsetParam = cfg.offset + random.nextInt(cfg.offsetRand + 1);
        }

        if (baseY < 1 || baseY + trunkHeight + 1 > world.maxY())
            return false;
        if (!isSoilOrFarm(world, x, baseY - 1, z)) return false;

        // Java method_29963: the whole trunk column plus one must be
        // replaceable (TwoLayersFeatureSize clip); a single blocking
        // block fails the tree since we have no minClippedHeight.
        for (int j = 0; j <= trunkHeight + 1; ++j) {
            const int k = j < cfg.limit ? cfg.lowerSize : cfg.upperSize;
            for (int dx = -k; dx <= k; ++dx)
                for (int dz = -k; dz <= k; ++dz)
                    if (!canReplace(world, x + dx, baseY + j, z + dz))
                        return false;
        }

        placeDirtPad(world, x, baseY - 1, z);

        // StraightTrunkPlacer.generate: vertical log column.
        for (int t = 0; t < trunkHeight; ++t) {
            if (canReplace(world, x, baseY + t, z))
                world.setBlock(x, baseY + t, z, cfg.trunk);
        }
        const int nodeY = baseY + trunkHeight;

        // FoliagePlacer.generate — blob cone for kind 0, spruce/pine
        // conifers for kinds 1/2.
        if (cfg.kind == 0) {
            // BlobFoliagePlacer: layers from offset down to
            // offset - foliageHeight; radius shrinks by j/2 per layer.
            for (int j = offsetParam; j >= offsetParam - foliageHeight; --j) {
                const int r = std::max(radiusParam - 1 - j / 2, 0);
                for (int dx = -r; dx <= r; ++dx) {
                    for (int dz = -r; dz <= r; ++dz) {
                        // isInvalidForLeaves: layer corners randomly
                        // skipped; bottom layer corners always skipped
                        // half the time (random.nextInt(2)==0 || y==0).
                        if (std::abs(dx) == r && std::abs(dz) == r &&
                            (random.nextInt(2) == 0 || j == 0))
                            continue;
                        if (canReplace(world, x + dx, nodeY + j, z + dz))
                            world.setBlock(x + dx, nodeY + j, z + dz,
                                           cfg.leaves);
                    }
                }
            }
        } else if (cfg.kind == 1) {
            // SpruceFoliagePlacer.generate: the layer half-size starts at
            // 0/1 and ramps upward (periodically resetting) as the scan
            // descends — a narrow tip at the top widening toward the
            // bottom of the foliage.
            int cur = random.nextInt(2), prev = 0, cap = 1;
            for (int m = offsetParam; m >= offsetParam - foliageHeight; --m) {
                placeConiferLayer(world, x, nodeY + m, z, cur, cfg.leaves);
                if (cur >= cap) {
                    cur = prev;
                    prev = 1;
                    cap = std::min(cap + 1, radiusParam);
                } else {
                    ++cur;
                }
            }
        } else {
            // PineFoliagePlacer.generate: half-size grows 0..radiusParam
            // top-down, then tapers one layer above the bottom.
            int r = 0;
            for (int m = offsetParam; m >= offsetParam - foliageHeight; --m) {
                placeConiferLayer(world, x, nodeY + m, z, r, cfg.leaves);
                if (r >= 1 && m == offsetParam - foliageHeight + 1) {
                    --r;
                    continue;
                }
                if (r >= radiusParam) continue;
                ++r;
            }
        }
        return true;
    }
};

const TreeFeatureImpl kTreeFeature;

} // namespace

const Feature* treeFeature() { return &kTreeFeature; }

} // namespace world::gen::feature
