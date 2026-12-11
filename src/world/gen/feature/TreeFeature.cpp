// Port of net.minecraft.world.gen.feature.TreeFeature (1.15+ placer
// system) reduced to the pieces the overworld biomes use: a
// StraightTrunkPlacer vertical trunk plus BlobFoliagePlacer (oak/birch)
// or a conical pine foliage (spruce). TreeFeatureConfig carries the
// flattened placer parameters; TwoLayersFeatureSize clips the canopy
// scan. Leaf distance-property propagation and TreeDecorators are not
// modeled — leaves are placed as their default state.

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
        const int foliageHeight = cfg.foliageHeight;
        const int radius = cfg.radius + random.nextInt(cfg.radiusRand + 1);
        const int offset = cfg.offset + random.nextInt(cfg.offsetRand + 1);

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

        // FoliagePlacer.generate — blob cone for kind 0, pine for kind 1.
        if (cfg.kind == 0) {
            // BlobFoliagePlacer: layers from offset down to
            // offset - foliageHeight; radius shrinks by j/2 per layer.
            for (int j = offset; j >= offset - foliageHeight; --j) {
                const int r = std::max(radius - 1 - j / 2, 0);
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
        } else {
            // Pine/spruce cone: widest at the bottom of the foliage,
            // narrowing to a point at nodeY + offset.
            for (int y = nodeY + offset;
                 y >= nodeY + offset - foliageHeight; --y) {
                const int step = nodeY + offset - y;
                const int r = std::max(radius - step / 2, step > 0 ? 1 : radius);
                for (int dx = -r; dx <= r; ++dx)
                    for (int dz = -r; dz <= r; ++dz)
                        if (canReplace(world, x + dx, y, z + dz))
                            world.setBlock(x + dx, y, z + dz, cfg.leaves);
            }
        }
        return true;
    }
};

const TreeFeatureImpl kTreeFeature;

} // namespace

const Feature* treeFeature() { return &kTreeFeature; }

} // namespace world::gen::feature
