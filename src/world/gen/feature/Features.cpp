// Feature implementations — ports of
// net.minecraft.world.gen.feature.{LakeFeature,OreFeature,DiskFeature,
// EmeraldOreFeature} plus DecoratedFeature::generate.

#include "world/gen/decorator/ConfiguredDecorator.h"
#include "world/gen/feature/Feature.h"
#include "world/gen/BiomeRegistry.h"
#include "block/Blocks.h"
#include "util/Random.h"
#include "util/math/BlockPos.h"

#include <algorithm>
#include <bitset>
#include <cmath>
#include <initializer_list>
#include <memory>
#include <unordered_map>
#include <vector>

namespace world::gen::feature {
namespace {

using Math::BlockPos;

std::uint16_t idOf(const char* name) {
    // stateId resolves names outside the base BlockId enum (cave_air,
    // runtime variants) by registering them on first use.
    return static_cast<std::uint16_t>(
        block::Blocks::stateId(name, {}));
}

int ceilInt(double v) { return static_cast<int>(std::ceil(v)); }
int floorInt(double v) { return static_cast<int>(std::floor(v)); }
double lerp(double t, double a, double b) { return a + t * (b - a); }

// ============================================================
// LakeFeature — port of net.minecraft.world.gen.feature.LakeFeature
// ============================================================
class LakeFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random, const BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& cfg = static_cast<const LakeFeatureConfig&>(config);
        BlockPos blockPos = pos;
        while (blockPos.getY() > 5 && isAirBlock(world.getBlock(
                   blockPos.getX(), blockPos.getY(), blockPos.getZ()))) {
            blockPos = blockPos.down();
        }
        if (blockPos.getY() <= 4) return false;
        blockPos = blockPos.down(4);
        const int chunkX = blockPos.getX() >> 4;
        const int chunkZ = blockPos.getZ() >> 4;
        if (world.hasVillageStructure(chunkX, chunkZ)) return false;

        std::bitset<2048> blob;
        const int ellipses = random.nextInt(4) + 4;
        for (int j = 0; j < ellipses; ++j) {
            const double d = random.nextDouble() * 6.0 + 3.0;
            const double e = random.nextDouble() * 4.0 + 2.0;
            const double f = random.nextDouble() * 6.0 + 3.0;
            const double g = random.nextDouble() * (16.0 - d - 2.0) + 1.0 + d / 2.0;
            const double h = random.nextDouble() * (8.0 - e - 4.0) + 2.0 + e / 2.0;
            const double k = random.nextDouble() * (16.0 - f - 2.0) + 1.0 + f / 2.0;
            for (int l = 1; l < 15; ++l) {
                for (int m = 1; m < 15; ++m) {
                    for (int n = 1; n < 7; ++n) {
                        const double o = (static_cast<double>(l) - g) / (d / 2.0);
                        const double p = (static_cast<double>(n) - h) / (e / 2.0);
                        const double q = (static_cast<double>(m) - k) / (f / 2.0);
                        const double r = o * o + p * p + q * q;
                        if (r < 1.0)
                            blob.set((l * 16 + m) * 8 + n);
                    }
                }
            }
        }

        const auto cellState = [&](int j, int t, int s) -> std::uint16_t {
            return world.getBlock(blockPos.getX() + j, blockPos.getY() + t,
                                  blockPos.getZ() + s);
        };
        const auto blobAt = [&](int j, int t, int s) -> bool {
            if (j < 0 || j > 15 || s < 0 || s > 15 || t < 0 || t > 7)
                return false;
            return blob.test((j * 16 + s) * 8 + t);
        };
        const auto boundary = [&](int j, int t, int s) -> bool {
            if (blobAt(j, t, s)) return false;
            return blobAt(j + 1, t, s) || blobAt(j - 1, t, s) ||
                   blobAt(j, t, s + 1) || blobAt(j, t, s - 1) ||
                   blobAt(j, t + 1, s) || blobAt(j, t - 1, s);
        };

        // Validation pass — the cavity walls must be solid (or already the
        // lake fluid below the fluid line); any other material aborts.
        for (int j = 0; j < 16; ++j) {
            for (int s = 0; s < 16; ++s) {
                for (int t = 0; t < 8; ++t) {
                    if (!boundary(j, t, s)) continue;
                    const std::uint16_t id = cellState(j, t, s);
                    if (t >= 4 && isFluidBlock(id)) return false;
                    if (t >= 4 || isSolidBlock(id) || id == cfg.state)
                        continue;
                    return false;
                }
            }
        }

        for (int j = 0; j < 16; ++j) {
            for (int s = 0; s < 16; ++s) {
                for (int t = 0; t < 8; ++t) {
                    if (!blob.test((j * 16 + s) * 8 + t)) continue;
                    world.setBlock(blockPos.getX() + j, blockPos.getY() + t,
                                   blockPos.getZ() + s,
                                   t >= 4 ? idOf("minecraft:cave_air")
                                          : cfg.state);
                }
            }
        }

        // Grass/mycelium dressing on the rim where dirt meets sky light.
        for (int j = 0; j < 16; ++j) {
            for (int s = 0; s < 16; ++s) {
                for (int t = 4; t < 8; ++t) {
                    if (!blob.test((j * 16 + s) * 8 + t)) continue;
                    const int bx = blockPos.getX() + j;
                    const int by = blockPos.getY() + t - 1;
                    const int bz = blockPos.getZ() + s;
                    if (!isNaturalDirtLakeBlock(world.getBlock(bx, by, bz)) ||
                        world.skyLight(bx, by + 1, bz) <= 0)
                        continue;
                    const auto& biome = world.biomeAt(bx, bz);
                    world.setBlock(bx, by, bz,
                        biome.surfaceBlock == block::BlockId::MYCELIUM
                            ? idOf("minecraft:mycelium")
                            : idOf("minecraft:grass_block"));
                }
            }
        }

        const bool isLava = isFluidBlock(cfg.state) &&
            block::Blocks::fromRawId(cfg.state).name == "minecraft:lava";
        if (isLava) {
            // Reinforce the rim: boundary cells at/above the fluid line
            // have a 50% chance to become stone when currently solid.
            for (int j = 0; j < 16; ++j) {
                for (int s = 0; s < 16; ++s) {
                    for (int t = 0; t < 8; ++t) {
                        if (!boundary(j, t, s)) continue;
                        if (t >= 4 && random.nextInt(2) == 0) continue;
                        const int wx = blockPos.getX() + j;
                        const int wy = blockPos.getY() + t;
                        const int wz = blockPos.getZ() + s;
                        if (!isSolidBlock(world.getBlock(wx, wy, wz)))
                            continue;
                        world.setBlock(wx, wy, wz, idOf("minecraft:stone"));
                    }
                }
            }
        } else {
            // Water lakes in freezing biomes ice over. Java canSetSnow
            // checks BLOCK light < 10 — always true during worldgen —
            // plus temperature < 0.15 and a water FluidBlock at the cell.
            for (int j = 0; j < 16; ++j) {
                for (int s = 0; s < 16; ++s) {
                    const int wx = blockPos.getX() + j;
                    const int wy = blockPos.getY() + 4;
                    const int wz = blockPos.getZ() + s;
                    const auto& biome = world.biomeAt(wx, wz);
                    if (biome.temperature >= 0.15f) continue;
                    if (!(wy >= 0 && wy < 256)) continue;
                    if (!isWaterBlock(world.getBlock(wx, wy, wz))) continue;
                    world.setBlock(wx, wy, wz, idOf("minecraft:ice"));
                }
            }
        }
        return true;
    }

private:
    // Java Block.isNaturalDirt — DIRT, COARSE_DIRT, PODZOL only.
    static bool isNaturalDirtLakeBlock(std::uint16_t id) {
        const auto& def = block::Blocks::fromRawId(id);
        return def.name == "minecraft:dirt" ||
               def.name == "minecraft:coarse_dirt" ||
               def.name == "minecraft:podzol";
    }
};

// ============================================================
// OreFeature — port of net.minecraft.world.gen.feature.OreFeature
// ============================================================
class OreFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random, const BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& cfg = static_cast<const OreFeatureConfig&>(config);
        const float f = random.nextFloat() * static_cast<float>(M_PI);
        const float g = static_cast<float>(cfg.size) / 8.0f;
        const int i = ceilInt((static_cast<float>(cfg.size) / 16.0f * 2.0f
                               + 1.0f) / 2.0f);
        const double d = static_cast<float>(pos.getX()) + std::sin(f) * g;
        const double e = static_cast<float>(pos.getX()) - std::sin(f) * g;
        const double h = static_cast<float>(pos.getZ()) + std::cos(f) * g;
        const double j = static_cast<float>(pos.getZ()) - std::cos(f) * g;
        const int k = 2;
        const double l = pos.getY() + random.nextInt(3) - 2;
        const double m = pos.getY() + random.nextInt(3) - 2;
        const int n = pos.getX() - ceilInt(g) - i;
        const int o = pos.getY() - 2 - i;
        const int p = pos.getZ() - ceilInt(g) - i;
        const int q = 2 * (ceilInt(g) + i);
        const int r = 2 * (2 + i);
        for (int s = n; s <= n + q; ++s) {
            for (int t = p; t <= p + q; ++t) {
                if (o > world.topY(HeightmapKind::OCEAN_FLOOR_WG, s, t))
                    continue;
                return generateVeinPart(world, random, cfg, d, e, h, j, l, m,
                                        n, o, p, q, r);
            }
        }
        return false;
    }

private:
    bool targetMatches(OreFeatureConfig::Target target, std::uint16_t id) const {
        const auto& def = block::Blocks::fromRawId(id);
        if (target == OreFeatureConfig::Target::NETHERRACK)
            return def.name == "minecraft:netherrack";
        return def.name == "minecraft:stone" ||
               def.name == "minecraft:granite" ||
               def.name == "minecraft:diorite" ||
               def.name == "minecraft:andesite";
    }

    bool generateVeinPart(FeatureWorld& world, Random& random,
                          const OreFeatureConfig& cfg,
                          double startX, double endX, double startZ, double endZ,
                          double startY, double endY,
                          int x, int y, int z, int size, int i) const {
        int placed = 0;
        std::vector<bool> bits(
            static_cast<std::size_t>(size) * i * size, false);
        double ds[64 * 4];  // config.size <= 64 in vanilla tables
        const int count = std::min(cfg.size, 64);
        for (int k = 0; k < count; ++k) {
            const float f = static_cast<float>(k) / static_cast<float>(cfg.size);
            const double dd = lerp(f, startX, endX);
            const double ee = lerp(f, startY, endY);
            const double gg = lerp(f, startZ, endZ);
            const double hh = random.nextDouble() * cfg.size / 16.0;
            const double ll = ((std::sin(M_PI * f) + 1.0f) * hh + 1.0) / 2.0;
            ds[k * 4 + 0] = dd; ds[k * 4 + 1] = ee;
            ds[k * 4 + 2] = gg; ds[k * 4 + 3] = ll;
        }
        for (int k = 0; k < count - 1; ++k) {
            if (ds[k * 4 + 3] <= 0.0) continue;
            for (int m = k + 1; m < count; ++m) {
                if (ds[m * 4 + 3] <= 0.0) continue;
                const double h = ds[k * 4 + 3] - ds[m * 4 + 3];
                const double d = ds[k * 4 + 0] - ds[m * 4 + 0];
                const double e = ds[k * 4 + 1] - ds[m * 4 + 1];
                const double g = ds[k * 4 + 2] - ds[m * 4 + 2];
                if (!(h * h > d * d + e * e + g * g)) continue;
                if (h > 0.0) ds[m * 4 + 3] = -1.0;
                else         ds[k * 4 + 3] = -1.0;
            }
        }
        for (int k = 0; k < count; ++k) {
            const double n2 = ds[k * 4 + 3];
            if (n2 < 0.0) continue;
            const double o2 = ds[k * 4 + 0];
            const double p2 = ds[k * 4 + 1];
            const double q2 = ds[k * 4 + 2];
            const int r2 = std::max(floorInt(o2 - n2), x);
            const int s2 = std::max(floorInt(p2 - n2), y);
            const int t2 = std::max(floorInt(q2 - n2), z);
            const int u = std::max(floorInt(o2 + n2), r2);
            const int v = std::max(floorInt(p2 + n2), s2);
            const int w = std::max(floorInt(q2 + n2), t2);
            for (int aa = r2; aa <= u; ++aa) {
                const double ab = (aa + 0.5 - o2) / n2;
                if (!(ab * ab < 1.0)) continue;
                for (int ac = s2; ac <= v; ++ac) {
                    const double ad = (ac + 0.5 - p2) / n2;
                    if (!(ab * ab + ad * ad < 1.0)) continue;
                    for (int ae = t2; ae <= w; ++ae) {
                        const double af = (ae + 0.5 - q2) / n2;
                        if (!(ab * ab + ad * ad + af * af < 1.0)) continue;
                        const int ag = aa - x + (ac - y) * size
                                     + (ae - z) * size * i;
                        if (ag < 0 || ag >= static_cast<int>(bits.size()) ||
                            bits[ag])
                            continue;
                        bits[ag] = true;
                        if (!targetMatches(cfg.target,
                                world.getBlock(aa, ac, ae)))
                            continue;
                        world.setBlock(aa, ac, ae, cfg.state);
                        ++placed;
                    }
                }
            }
        }
        return placed > 0;
    }
};

// ============================================================
// DiskFeature — port of net.minecraft.world.gen.feature.DiskFeature
// ============================================================
class DiskFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random, const BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& cfg = static_cast<const DiskFeatureConfig&>(config);
        if (!isWaterBlock(world.getBlock(pos.getX(), pos.getY(), pos.getZ())))
            return false;
        int placed = 0;
        const int j = random.nextInt(cfg.radius - 2) + 2;
        for (int k = pos.getX() - j; k <= pos.getX() + j; ++k) {
            for (int l = pos.getZ() - j; l <= pos.getZ() + j; ++l) {
                const int m = k - pos.getX();
                const int n = l - pos.getZ();
                if (m * m + n * n > j * j) continue;
                for (int o = pos.getY() - cfg.ySize;
                     o <= pos.getY() + cfg.ySize; ++o) {
                    const std::uint16_t cur =
                        world.getBlock(k, o, l);
                    for (const std::uint16_t target : cfg.targets) {
                        // Java compares block identity — variants of the
                        // same block share `name`.
                        if (block::Blocks::fromRawId(target).name !=
                            block::Blocks::fromRawId(cur).name)
                            continue;
                        world.setBlock(k, o, l, cfg.state);
                        ++placed;
                        break;  // Java `continue block2` — next (k,l) cell
                    }
                }
            }
        }
        return placed > 0;
    }
};

// ============================================================
// EmeraldOreFeature — trivial: stone -> emerald ore at pos.
// ============================================================
class EmeraldOreFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random&,
                  const BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& cfg = static_cast<const EmeraldOreFeatureConfig&>(config);
        const std::uint16_t cur =
            world.getBlock(pos.getX(), pos.getY(), pos.getZ());
        if (block::Blocks::fromRawId(cur).name ==
            block::Blocks::fromRawId(cfg.target).name)
            world.setBlock(pos.getX(), pos.getY(), pos.getZ(), cfg.state);
        return true;
    }
};

// ============================================================
// FreezeTopLayerFeature — port of
// net.minecraft.world.gen.feature.FreezeTopLayerFeature: per column,
// ice on exposed water and a snow layer on exposed ground when the
// biome temperature is below 0.15 (Java Biome.canSetIce/canSetSnow).
// ============================================================
class FreezeTopLayerFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random&,
                  const BlockPos& pos,
                  const FeatureConfig&) const override {
        for (int i = 0; i < 16; ++i) {
            for (int j = 0; j < 16; ++j) {
                const int x = pos.getX() + i;
                const int z = pos.getZ() + j;
                const int y = world.topY(HeightmapKind::MOTION_BLOCKING,
                                         x, z);
                const auto& biome = world.biomeAt(x, z);
                if (biome.temperature >= 0.15f) continue;
                const std::uint16_t below = world.getBlock(x, y - 1, z);
                const std::uint16_t at = world.getBlock(x, y, z);
                // canSetIce(pos.down, doWaterCheck=false): water -> ice.
                if (below != 0 && block::Blocks::fromRawId(below).fluid &&
                    block::Blocks::fromRawId(below).name ==
                        "minecraft:water")
                    world.setBlock(x, y - 1, z, iceId_);
                // canSetSnow(pos): air + solid below -> snow layer.
                if (!isAirBlock(at) || y < 1 || y >= world.maxY()) continue;
                if (!block::Blocks::fromRawId(below).solid) continue;
                world.setBlock(x, y, z, snowId_);
                // SnowyBlock.SNOWY on the block below (grass/mycelium/
                // podzol) so it renders the snowy top texture.
                const auto& belowName = block::Blocks::fromRawId(below).name;
                if (belowName == "minecraft:grass_block" ||
                    belowName == "minecraft:mycelium" ||
                    belowName == "minecraft:podzol") {
                    world.setBlock(x, y - 1, z,
                        static_cast<std::uint16_t>(block::Blocks::stateId(
                            belowName, {{"snowy", "true"}})));
                }
            }
        }
        return true;
    }
private:
    const std::uint16_t iceId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:ice", {}));
    const std::uint16_t snowId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:snow", {}));
};

// ============================================================
// RandomPatchFeature — port of
// net.minecraft.world.gen.feature.RandomPatchFeature: scatter weighted
// blocks in a spread box. The block BELOW the candidate must pass the
// whitelist/blacklist name checks; canReplace allows overwriting
// non-solid "replaceable" blocks; placer handles simple/double/column.
// ============================================================
namespace {

bool belowNameIn(const std::vector<std::string>& names,
                 const std::string& name) {
    for (const auto& n : names) if (n == name) return true;
    return false;
}

bool isSoilBlockName(const std::string& n) {
    return n == "minecraft:grass_block" || n == "minecraft:dirt" ||
           n == "minecraft:podzol" || n == "minecraft:mycelium" ||
           n == "minecraft:coarse_dirt" || n == "minecraft:rooted_dirt" ||
           n == "minecraft:farmland" || n == "minecraft:grass_path";
}

// Java Block.canPlaceAt approximation for scatter features: plants
// require a dirt-family block below (Java's canPlantOn set), not just
// any solid — this is what keeps grass off bare stone. Water covers
// lily pad; sand/gravel cover dead bushes/cacti/sugar cane.
bool scatterCanPlace(FeatureWorld& world, int x, int y, int z,
                     std::uint16_t state) {
    const std::uint16_t belowId = world.getBlock(x, y - 1, z);
    const auto& below = block::Blocks::fromRawId(belowId);
    const std::string& n = below.name;
    // Only true water plants may sit on water (Java
    // LilyPadBlock.canPlaceAt requires water below) — without this gate
    // every grass/flower patch also scatters onto the surface.
    if (isWaterBlock(belowId))
        return block::Blocks::fromRawId(state).name == "minecraft:lily_pad";
    if (isSoilBlockName(n) ||
        n == "minecraft:sand" || n == "minecraft:red_sand" ||
        n == "minecraft:gravel" || n == "minecraft:cactus")
        return true;
    return false;
}

} // namespace

class RandomPatchFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c =
            static_cast<const RandomPatchFeatureConfig&>(config);
        if (c.states.empty()) return false;
        // WeightedBlockStateProvider.getBlockState.
        int total = 0;
        for (const auto& s : c.states) total += s.second;
        int pick = total > 1 ? random.nextInt(total) : 0;
        std::uint16_t state = c.states.front().first;
        for (const auto& s : c.states) {
            pick -= s.second;
            if (pick < 0) { state = s.first; break; }
        }
        // project -> WORLD_SURFACE_WG top; otherwise use the decorator pos.
        int baseX = pos.getX(), baseY = pos.getY(), baseZ = pos.getZ();
        if (c.project)
            baseY = world.topY(HeightmapKind::WORLD_SURFACE_WG, baseX, baseZ);
        int placed = 0;
        for (int t = 0; t < c.tries; ++t) {
            const int mx = baseX + random.nextInt(c.spreadX + 1) -
                           random.nextInt(c.spreadX + 1);
            const int my = baseY + random.nextInt(c.spreadY + 1) -
                           random.nextInt(c.spreadY + 1);
            const int mz = baseZ + random.nextInt(c.spreadZ + 1) -
                           random.nextInt(c.spreadZ + 1);
            if (my < world.minY() || my + 1 >= world.maxY()) continue;
            const std::uint16_t target = world.getBlock(mx, my, mz);
            if (!isAirBlock(target)) {
                if (!c.canReplace ||
                    block::Blocks::fromRawId(target).solid ||
                    block::Blocks::fromRawId(target).fluid)
                    continue;
            }
            const auto& below =
                block::Blocks::fromRawId(world.getBlock(mx, my - 1, mz));
            if (!c.whitelist.empty() &&
                !belowNameIn(c.whitelist, below.name)) continue;
            if (belowNameIn(c.blacklist, below.name)) continue;
            if (!scatterCanPlace(world, mx, my, mz, state)) continue;
            if (c.needsWater) {
                const int by = my - 1;
                bool water = false;
                const int dx[4] = {-1, 1, 0, 0};
                const int dz[4] = {0, 0, -1, 1};
                for (int d = 0; d < 4 && !water; ++d)
                    water = isWaterBlock(world.getBlock(mx + dx[d], by,
                                                        mz + dz[d]));
                if (!water) continue;
            }
            if (c.placer == 1) {
                // DoublePlantPlacer: TallPlantBlock.placeAt — lower + upper.
                const std::string& n =
                    block::Blocks::fromRawId(state).name;
                world.setBlock(mx, my, mz,
                    static_cast<std::uint16_t>(block::Blocks::stateId(
                        n, {{"half", "lower"}})));
                world.setBlock(mx, my + 1, mz,
                    static_cast<std::uint16_t>(block::Blocks::stateId(
                        n, {{"half", "upper"}})));
            } else if (c.placer == 2) {
                // ColumnPlacer: minSize + rand(nextInt(rand(extra+1)+1)).
                int h = c.columnMin +
                        random.nextInt(random.nextInt(c.columnExtra + 1) + 1);
                for (int y = 0; y < h && my + y < world.maxY(); ++y)
                    world.setBlock(mx, my + y, mz, state);
            } else {
                world.setBlock(mx, my, mz, state);
            }
            ++placed;
        }
        return placed > 0;
    }
};

// ---- SeaPickleFeature (Java SeaPickleFeature) ----
class SeaPickleFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c =
            static_cast<const SeaPickleFeatureConfig&>(config);
        const std::uint16_t pickle = static_cast<std::uint16_t>(
            block::Blocks::stateId("minecraft:sea_pickle",
                                   {{"pickles", "1"}}));
        int placed = 0;
        for (int i = 0; i < c.count; ++i) {
            const int x = pos.getX() + random.nextInt(8) -
                          random.nextInt(8);
            const int z = pos.getZ() + random.nextInt(8) -
                          random.nextInt(8);
            const int y = world.topY(HeightmapKind::OCEAN_FLOOR_WG, x, z);
            // Java: the cell must be water and the pickle must fit.
            if (!isWaterBlock(world.getBlock(x, y, z))) continue;
            if (world.getBlock(x, y + 1, z) != 0 &&
                block::Blocks::fromRawId(world.getBlock(x, y + 1, z)).solid)
                continue;
            world.setBlock(x, y, z, pickle);
            ++placed;
        }
        return placed > 0;
    }
};

// ---- SeagrassFeature (Java SeagrassFeature) ----
class SeagrassFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c =
            static_cast<const SeagrassFeatureConfig&>(config);
        const std::uint16_t seagrass = static_cast<std::uint16_t>(
            block::Blocks::stateId("minecraft:seagrass", {}));
        const std::uint16_t tallLow = static_cast<std::uint16_t>(
            block::Blocks::stateId("minecraft:tall_seagrass",
                                   {{"half", "lower"}}));
        const std::uint16_t tallUp = static_cast<std::uint16_t>(
            block::Blocks::stateId("minecraft:tall_seagrass",
                                   {{"half", "upper"}}));
        int placed = 0;
        for (int i = 0; i < c.count; ++i) {
            const int x = pos.getX() + random.nextInt(8) -
                          random.nextInt(8);
            const int z = pos.getZ() + random.nextInt(8) -
                          random.nextInt(8);
            const int y = world.topY(HeightmapKind::OCEAN_FLOOR_WG, x, z);
            if (!isWaterBlock(world.getBlock(x, y, z))) continue;
            // Java canPlaceAt: water below/around and headroom above.
            if (!isWaterBlock(world.getBlock(x, y - 1, z)) &&
                !block::Blocks::fromRawId(world.getBlock(x, y - 1, z)).solid)
                continue;
            if (random.nextDouble() < c.tallSeagrassProbability) {
                if (isWaterBlock(world.getBlock(x, y + 1, z))) {
                    world.setBlock(x, y, z, tallLow);
                    world.setBlock(x, y + 1, z, tallUp);
                }
            } else {
                world.setBlock(x, y, z, seagrass);
            }
            ++placed;
        }
        return placed > 0;
    }
};

// ---- IcePatchFeature (Java IcePatchFeature) ----
class IcePatchFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c = static_cast<const IcePatchFeatureConfig&>(config);
        int x = pos.getX(), y = pos.getY(), z = pos.getZ();
        while (isAirBlock(world.getBlock(x, y, z)) && y > 2) --y;
        if (block::Blocks::fromRawId(world.getBlock(x, y, z)).name !=
            "minecraft:snow_block")
            return false;
        const int r = random.nextInt(c.radius) + 2;
        for (int dx = -r; dx <= r; ++dx)
            for (int dz = -r; dz <= r; ++dz) {
                if (dx * dx + dz * dz > r * r) continue;
                for (int dy = -1; dy <= 1; ++dy) {
                    const int bx = x + dx, by = y + dy, bz = z + dz;
                    const auto& b =
                        block::Blocks::fromRawId(world.getBlock(bx, by, bz));
                    if (!isSoilBlockName(b.name) &&
                        b.name != "minecraft:snow_block" &&
                        b.name != "minecraft:ice")
                        continue;
                    world.setBlock(bx, by, bz, iceId_);
                }
            }
        return true;
    }
private:
    const std::uint16_t iceId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:ice", {}));
};

// ---- IceSpikeFeature (Java IceSpikeFeature) ----
class IceSpikeFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig&) const override {
        int x = pos.getX(), y = pos.getY(), z = pos.getZ();
        while (isAirBlock(world.getBlock(x, y, z)) && y > 2) --y;
        if (block::Blocks::fromRawId(world.getBlock(x, y, z)).name !=
            "minecraft:snow_block")
            return false;
        y += random.nextInt(4);
        const int i = random.nextInt(4) + 7;         // height
        const int j = i / 4 + random.nextInt(2);     // max radius
        int baseY = y;
        if (j > 1 && random.nextInt(60) == 0) {
            baseY = y + 10 + random.nextInt(30);
            y = baseY;  // Java mutates blockPos.up(10+rand) -> y += ...
        }
        for (int k = 0; k < i; ++k) {
            const float f = (1.0f - static_cast<float>(k) / i) * j;
            const int l = static_cast<int>(std::ceil(f));
            for (int m = -l; m <= l; ++m) {
                const float g = std::abs(m) - 0.25f;
                for (int n = -l; n <= l; ++n) {
                    const float h = std::abs(n) - 0.25f;
                    if ((m != 0 || n != 0) && g * g + h * h > f * f)
                        continue;
                    if ((m == -l || m == l || n == -l || n == l) &&
                        random.nextFloat() > 0.75f)
                        continue;
                    const int bx = x + m, by = y + k, bz = z + n;
                    const auto& b =
                        block::Blocks::fromRawId(world.getBlock(bx, by, bz));
                    if (isAirBlock(world.getBlock(bx, by, bz)) ||
                        isSoilBlockName(b.name) ||
                        b.name == "minecraft:snow_block" ||
                        b.name == "minecraft:ice")
                        world.setBlock(bx, by, bz, packedIceId_);
                    if (k == 0 || l <= 1) continue;
                    const int cy = y - k;
                    const auto& cb =
                        block::Blocks::fromRawId(world.getBlock(bx, cy, bz));
                    if (!isAirBlock(world.getBlock(bx, cy, bz)) &&
                        !isSoilBlockName(cb.name) &&
                        cb.name != "minecraft:snow_block" &&
                        cb.name != "minecraft:ice")
                        continue;
                    world.setBlock(bx, cy, bz, packedIceId_);
                }
            }
        }
        // Base skirt: packed ice column down from y-1.
        int k = j - 1;
        if (k < 0) k = 0; else if (k > 1) k = 1;
        for (int o = -k; o <= k; ++o)
            for (int l = -k; l <= k; ++l) {
                int py = y - 1;
                int p = 50;
                if (std::abs(o) == 1 && std::abs(l) == 1)
                    p = random.nextInt(5);
                const int bx = x + o, bz = z + l;
                while (py > 50) {
                    const auto& b = block::Blocks::fromRawId(
                        world.getBlock(bx, py, bz));
                    const bool replaceable =
                        isAirBlock(world.getBlock(bx, py, bz)) ||
                        isSoilBlockName(b.name) ||
                        b.name == "minecraft:snow_block" ||
                        b.name == "minecraft:ice" ||
                        b.name == "minecraft:packed_ice";
                    if (!replaceable) break;
                    world.setBlock(bx, py, bz, packedIceId_);
                    --py;
                    if (--p <= 0) {
                        py -= random.nextInt(5) + 1;
                        p = random.nextInt(5);
                    }
                }
            }
        (void)baseY;
        return true;
    }
private:
    const std::uint16_t packedIceId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:packed_ice", {}));
};

// ---- VinesFeature (Java VinesFeature) ----
// For each chunk column, scan top-down for air cells touching a solid
// face and hang a vine with the matching facing property.
class VinesFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig&) const override {
        // Java vines grow on any solid side face; we approximate with
        // the four horizontal props (up/down vines unsupported).
        static const char* kDirs[4] = {"north", "south", "east", "west"};
        static const int kDX[4] = {0, 0, -1, 1};
        static const int kDZ[4] = {-1, 1, 0, 0};
        for (int i = pos.getX(); i < pos.getX() + 16; ++i) {
            for (int j = pos.getZ(); j < pos.getZ() + 16; ++j) {
                const int top = world.topY(HeightmapKind::WORLD_SURFACE_WG,
                                           i, j);
                // Java iterates every Y from the decorator pos upward;
                // vines attach to cliff faces, so scan a window below the
                // surface top as well.
                for (int y = std::min(top, world.maxY() - 1); y > 1; --y) {
                    const int x = i + random.nextInt(4) - random.nextInt(4);
                    const int z = j + random.nextInt(4) - random.nextInt(4);
                    if (!isAirBlock(world.getBlock(x, y, z))) continue;
                    for (int d = 0; d < 4; ++d) {
                        const auto& n = block::Blocks::fromRawId(
                            world.getBlock(x + kDX[d], y, z + kDZ[d]));
                        if (!n.solid) continue;
                        world.setBlock(x, y, z,
                            static_cast<std::uint16_t>(block::Blocks::stateId(
                                "minecraft:vine",
                                {{kDirs[d], "true"}})));
                        break;
                    }
                }
            }
        }
        return true;
    }
};

// ---- SpringFeature (Java SpringFeature) ----
class SpringFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random&,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c =
            static_cast<const SpringFeatureConfig&>(config);
        const int x = pos.getX(), y = pos.getY(), z = pos.getZ();
        auto valid = [&](int bx, int by, int bz) {
            const std::string& n =
                block::Blocks::fromRawId(world.getBlock(bx, by, bz)).name;
            for (const auto& v : c.validBlocks)
                if (n == v) return true;
            return false;
        };
        auto air = [&](int bx, int by, int bz) {
            return isAirBlock(world.getBlock(bx, by, bz));
        };
        if (!valid(x, y + 1, z)) return false;
        if (c.requiresBlockBelow && !valid(x, y - 1, z)) return false;
        const std::uint16_t here = world.getBlock(x, y, z);
        if (!isAirBlock(here) && !valid(x, y, z)) return false;
        int rock = 0, hole = 0;
        if (valid(x - 1, y, z)) ++rock;
        if (valid(x + 1, y, z)) ++rock;
        if (valid(x, y, z - 1)) ++rock;
        if (valid(x, y, z + 1)) ++rock;
        if (valid(x, y - 1, z)) ++rock;
        if (air(x - 1, y, z)) ++hole;
        if (air(x + 1, y, z)) ++hole;
        if (air(x, y, z - 1)) ++hole;
        if (air(x, y, z + 1)) ++hole;
        if (air(x, y - 1, z)) ++hole;
        if (rock == c.rockCount && hole == c.holeCount) {
            world.setBlock(x, y, z, c.state);
            return true;
        }
        return false;
    }
};

// ---- HugeMushroomFeature (Java HugeMushroomFeature + red/brown) ----
namespace {

bool mushroomSoilName(const std::string& n) {
    return isSoilBlockName(n) || n == "minecraft:nylium" ||
           n == "minecraft:mycelium";
}

std::uint16_t mushroomState(const char* name,
                            std::initializer_list<
                                std::pair<const char*, const char*>> props) {
    std::unordered_map<std::string, std::string> p;
    for (auto& kv : props) p[kv.first] = kv.second;
    return static_cast<std::uint16_t>(
        block::Blocks::stateId(name, p));
}

} // namespace

class HugeMushroomFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c =
            static_cast<const HugeMushroomFeatureConfig&>(config);
        int height = random.nextInt(3) + 4;
        if (random.nextInt(12) == 0) height *= 2;
        const int x = pos.getX(), y = pos.getY(), z = pos.getZ();
        if (!canGenerate(world, x, y, z, height, c)) return false;
        generateCap(world, random, x, y, z, height, c);
        // generateStem — single column, skips opaque cells.
        const std::uint16_t stem = static_cast<std::uint16_t>(
            block::Blocks::stateId("minecraft:mushroom_stem", {}));
        for (int i = 0; i < height; ++i) {
            const int sy = y + i;
            if (sy >= world.maxY()) break;
            if (block::Blocks::fromRawId(world.getBlock(x, sy, z)).solid)
                continue;
            world.setBlock(x, sy, z, stem);
        }
        return true;
    }
private:
    int capSize(const HugeMushroomFeatureConfig& c,
                int /*i*/, int /*j*/, int y) const {
        // Java getCapSize(-1,-1,capSize,y): red -> capSize only at y==capSize
        // edge cases collapse to 0 for the -1 args; brown -> 0 for y<=3.
        if (c.kind == 1) return y <= 3 ? 0 : c.capSize;
        return 0;  // red: getCapSize(-1,-1,...) is always 0
    }

    bool canGenerate(FeatureWorld& world, int x, int y, int z,
                     int height, const HugeMushroomFeatureConfig& c) const {
        if (y < 1 || y + height + 1 >= world.maxY()) return false;
        if (!mushroomSoilName(block::Blocks::fromRawId(
                world.getBlock(x, y - 1, z)).name))
            return false;
        for (int j = 0; j <= height; ++j) {
            const int k = capSize(c, -1, -1, j);
            for (int l = -k; l <= k; ++l)
                for (int m = -k; m <= k; ++m) {
                    const auto& b = block::Blocks::fromRawId(
                        world.getBlock(x + l, y + j, z + m));
                    if (isAirBlock(world.getBlock(x + l, y + j, z + m)) ||
                        b.name.find("leaves") != std::string::npos)
                        continue;
                    return false;
                }
        }
        return true;
    }

    std::uint16_t capState(const HugeMushroomFeatureConfig& c,
                           bool up, bool west, bool east,
                           bool north, bool south) const {
        const char* name = c.kind == 1
            ? "minecraft:brown_mushroom_block"
            : "minecraft:red_mushroom_block";
        // Java cap states set UP/WEST/EAST/NORTH/SOUTH; DOWN keeps its
        // default (true) — the bottom face always shows the outer skin.
        return mushroomState(name, {{"up", up ? "true" : "false"},
                                    {"down", "true"},
                                    {"west", west ? "true" : "false"},
                                    {"east", east ? "true" : "false"},
                                    {"north", north ? "true" : "false"},
                                    {"south", south ? "true" : "false"}});
    }

    void generateCap(FeatureWorld& world, Random& random, int x, int y,
                     int z, int height,
                     const HugeMushroomFeatureConfig& c) const {
        const int cs = c.capSize;
        if (c.kind == 1) {
            // HugeBrownMushroomFeature.generateCap — single layer.
            for (int j = -cs; j <= cs; ++j)
                for (int k = -cs; k <= cs; ++k) {
                    const bool jl = j == -cs, jh = j == cs;
                    const bool kl = k == -cs, kh = k == cs;
                    const bool jEdge = jl || jh, kEdge = kl || kh;
                    if (jEdge && kEdge) continue;  // corners
                    const int bx = x + j, by = y + height, bz = z + k;
                    if (block::Blocks::fromRawId(world.getBlock(bx, by, bz))
                            .solid)
                        continue;
                    // Java HugeBrownMushroomFeature sets WEST/EAST/
                    // NORTH/SOUTH only — UP keeps its default (true),
                    // DOWN likewise. Passing up=false here rendered the
                    // cap's top face with the inside texture.
                    world.setBlock(bx, by, bz,
                        capState(c, true,
                                 jl || (kEdge && j == 1 - cs),
                                 jh || (kEdge && j == cs - 1),
                                 kl || (jEdge && k == 1 - cs),
                                 kh || (jEdge && k == cs - 1)));
                }
            return;
        }
        // HugeRedMushroomFeature.generateCap — 4-layer tapered cap.
        for (int i = height - 3; i <= height; ++i) {
            const int j = i < height ? cs : cs - 1;
            const int k = cs - 2;
            for (int l = -j; l <= j; ++l)
                for (int m = -j; m <= j; ++m) {
                    const bool lx = l == -j || l == j;
                    const bool mz = m == -j || m == j;
                    if (i < height && lx == mz) continue;
                    const int bx = x + l, by = y + i, bz = z + m;
                    if (block::Blocks::fromRawId(world.getBlock(bx, by, bz))
                            .solid)
                        continue;
                    world.setBlock(bx, by, bz,
                        capState(c, i >= height - 1, l < -k, l > k,
                                 m < -k, m > k));
                }
        }
    }
};

// ---- BambooFeature (Java BambooFeature) ----
class BambooFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c = static_cast<const ProbabilityConfig&>(config);
        const int x = pos.getX(), y = pos.getY(), z = pos.getZ();
        if (!isAirBlock(world.getBlock(x, y, z))) return false;
        const auto& below = block::Blocks::fromRawId(
            world.getBlock(x, y - 1, z));
        // BambooBlock.canPlaceAt: BAMBOO_PLANTABLE_ON (dirt family) or
        // another bamboo stalk — not bare stone.
        if (!isSoilBlockName(below.name) &&
            below.name != "minecraft:bamboo" &&
            below.name != "minecraft:bamboo_sapling")
            return false;
        const int height = random.nextInt(12) + 5;
        if (random.nextFloat() < c.probability) {
            const int r = random.nextInt(4) + 1;
            for (int dx = -r; dx <= r; ++dx)
                for (int dz = -r; dz <= r; ++dz) {
                    if (dx * dx + dz * dz > r * r) continue;
                    const int sx = x + dx, sz = z + dz;
                    const int sy = world.topY(
                        HeightmapKind::WORLD_SURFACE_WG, sx, sz) - 1;
                    if (isSoilBlockName(block::Blocks::fromRawId(
                            world.getBlock(sx, sy, sz)).name))
                        world.setBlock(sx, sy, sz, podzolId_);
                }
        }
        const std::uint16_t bamboo = static_cast<std::uint16_t>(
            block::Blocks::stateId("minecraft:bamboo", {}));
        int placed = 0;
        for (int i = 0; i < height &&
                        isAirBlock(world.getBlock(x, y + i, z)); ++i) {
            world.setBlock(x, y + i, z, bamboo);
            ++placed;
        }
        if (placed >= 3) {
            // BAMBOO_TOP_1/2/3 — leaves small -> none as it tapers.
            world.setBlock(x, y + placed, z, bambooTop("small"));
            world.setBlock(x, y + placed - 1, z, bambooTop("none"));
            world.setBlock(x, y + placed - 2, z, bambooTop("none"));
        }
        return placed > 0;
    }
private:
    static std::uint16_t bambooTop(const char* leaves) {
        return static_cast<std::uint16_t>(block::Blocks::stateId(
            "minecraft:bamboo", {{"leaves", leaves}}));
    }
    const std::uint16_t podzolId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:podzol", {}));
};

// ---- KelpFeature (Java KelpFeature) ----
class KelpFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig&) const override {
        const int x = pos.getX(), z = pos.getZ();
        int y = world.topY(HeightmapKind::OCEAN_FLOOR_WG, x, z);
        if (!isWaterBlock(world.getBlock(x, y, z))) return false;
        const std::uint16_t kelp = static_cast<std::uint16_t>(
            block::Blocks::stateId("minecraft:kelp", {}));
        const std::uint16_t kelpPlant = static_cast<std::uint16_t>(
            block::Blocks::stateId("minecraft:kelp_plant", {}));
        const int k = 1 + random.nextInt(10);
        int placed = 0;
        for (int l = 0; l <= k; ++l) {
            const bool hereWater =
                isWaterBlock(world.getBlock(x, y, z));
            const bool aboveWater =
                isWaterBlock(world.getBlock(x, y + 1, z));
            if (hereWater && aboveWater) {
                if (l == k) {
                    world.setBlock(x, y, z, kelp);
                    ++placed;
                } else {
                    world.setBlock(x, y, z, kelpPlant);
                }
            } else if (l > 0) {
                // Head hit something — cap the stalk one below.
                const int cy = y - 1;
                if (isWaterBlock(world.getBlock(x, cy, z)) &&
                    !isKelp(world.getBlock(x, cy - 1, z))) {
                    world.setBlock(x, cy, z, kelp);
                    ++placed;
                }
                break;
            }
            ++y;
        }
        return placed > 0;
    }
private:
    static bool isKelp(std::uint16_t id) {
        const auto& n = block::Blocks::fromRawId(id).name;
        return n == "minecraft:kelp" || n == "minecraft:kelp_plant";
    }
};

// ---- BlueIceFeature (Java BlueIceFeature) ----
class BlueIceFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig&) const override {
        const int x = pos.getX(), y = pos.getY(), z = pos.getZ();
        if (y > world.seaLevel() - 1) return false;
        const std::string& here =
            block::Blocks::fromRawId(world.getBlock(x, y, z)).name;
        const std::string& below = block::Blocks::fromRawId(
            world.getBlock(x, y - 1, z)).name;
        if (here != "minecraft:water" && below != "minecraft:water")
            return false;
        // Java: at least one non-DOWN neighbor is packed ice.
        static const int kDX[5] = {1, -1, 0, 0, 0};
        static const int kDY[5] = {0, 0, 1, -1, 0};
        static const int kDZ[5] = {0, 0, 0, 1, -1};
        bool nearPacked = false;
        for (int d = 0; d < 5 && !nearPacked; ++d)
            nearPacked = block::Blocks::fromRawId(world.getBlock(
                x + kDX[d], y + kDY[d], z + kDZ[d])).name ==
                "minecraft:packed_ice";
        if (!nearPacked) return false;
        world.setBlock(x, y, z, blueIceId_);
        for (int i = 0; i < 200; ++i) {
            const int j = random.nextInt(5) - random.nextInt(6);
            int k = 3;
            if (j < 2) k += j / 2;
            if (k < 1) continue;
            const int bx = x + random.nextInt(k) - random.nextInt(k);
            const int by = y + j;
            const int bz = z + random.nextInt(k) - random.nextInt(k);
            const auto& b =
                block::Blocks::fromRawId(world.getBlock(bx, by, bz));
            if (!isAirBlock(world.getBlock(bx, by, bz)) &&
                b.name != "minecraft:water" &&
                b.name != "minecraft:packed_ice" &&
                b.name != "minecraft:ice")
                continue;
            for (int d = 0; d < 6; ++d) {
                static const int DX[6] = {1,-1,0,0,0,0};
                static const int DY[6] = {0,0,1,-1,0,0};
                static const int DZ[6] = {0,0,0,0,1,-1};
                if (block::Blocks::fromRawId(world.getBlock(
                        bx + DX[d], by + DY[d], bz + DZ[d])).name ==
                    "minecraft:blue_ice") {
                    world.setBlock(bx, by, bz, blueIceId_);
                    break;
                }
            }
        }
        return true;
    }
private:
    const std::uint16_t blueIceId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:blue_ice", {}));
};

// ---- FillLayerFeature (Java FillLayerFeature) ----
class FillLayerFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random&,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c = static_cast<const FillLayerFeatureConfig&>(config);
        for (int i = 0; i < 16; ++i)
            for (int j = 0; j < 16; ++j) {
                const int x = pos.getX() + i, z = pos.getZ() + j;
                if (isAirBlock(world.getBlock(x, c.height, z)))
                    world.setBlock(x, c.height, z, c.state);
            }
        return true;
    }
};

// ---- RandomBooleanFeature (Java RandomBooleanFeature) ----
class RandomBooleanFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c =
            static_cast<const RandomBooleanFeatureConfig&>(config);
        return random.nextBoolean()
            ? c.featureTrue.generate(world, random, pos)
            : c.featureFalse.generate(world, random, pos);
    }
};

// ---- ForestRockFeature (Java ForestRockFeature) ----
class ForestRockFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c =
            static_cast<const ForestRockFeatureConfig&>(config);
        int x = pos.getX(), y = pos.getY(), z = pos.getZ();
        // Descend to the first solid/stone floor.
        for (;;) {
            const int by = y - 1;
            if (by <= 3) return false;
            const auto& b =
                block::Blocks::fromRawId(world.getBlock(x, by, z));
            const bool stop = b.solid || isSoilBlockName(b.name) ||
                b.name == "minecraft:stone" ||
                b.name == "minecraft:andesite" ||
                b.name == "minecraft:diorite" ||
                b.name == "minecraft:granite";
            if (stop) break;
            --y;
        }
        int radius = c.startRadius;
        for (int j = 0; radius >= 0 && j < 3; ++j) {
            const int k = radius + random.nextInt(2);
            const int l = radius + random.nextInt(2);
            const int m = radius + random.nextInt(2);
            const float f = (k + l + m) * 0.333f + 0.5f;
            for (int dx = -k; dx <= k; ++dx)
                for (int dy = -l; dy <= l; ++dy)
                    for (int dz = -m; dz <= m; ++dz) {
                        const double d2 =
                            static_cast<double>(dx * dx + dy * dy +
                                                dz * dz);
                        if (d2 > static_cast<double>(f * f)) continue;
                        world.setBlock(x + dx, y + dy, z + dz, c.state);
                    }
            x += -(radius + 1) + random.nextInt(2 + radius * 2);
            y += -random.nextInt(2);  // 0 - nextInt(2)
            z += -(radius + 1) + random.nextInt(2 + radius * 2);
        }
        return true;
    }
};

// ---- DesertWellFeature (Java DesertWellFeature) ----
class DesertWellFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random&,
                  const Math::BlockPos& pos,
                  const FeatureConfig&) const override {
        int x = pos.getX(), y = pos.getY() + 1, z = pos.getZ();
        while (isAirBlock(world.getBlock(x, y, z)) && y > 2) --y;
        if (block::Blocks::fromRawId(world.getBlock(x, y, z)).name !=
            "minecraft:sand")
            return false;
        // No two-deep air pockets under the well footprint.
        for (int dx = -2; dx <= 2; ++dx)
            for (int dz = -2; dz <= 2; ++dz)
                if (isAirBlock(world.getBlock(x + dx, y - 1, z + dz)) &&
                    isAirBlock(world.getBlock(x + dx, y - 2, z + dz)))
                    return false;
        for (int dy = -1; dy <= 0; ++dy)
            for (int dx = -2; dx <= 2; ++dx)
                for (int dz = -2; dz <= 2; ++dz)
                    world.setBlock(x + dx, y + dy, z + dz, sandstoneId_);
        world.setBlock(x, y, z, waterId_);
        world.setBlock(x - 1, y, z, waterId_);
        world.setBlock(x + 1, y, z, waterId_);
        world.setBlock(x, y, z - 1, waterId_);
        world.setBlock(x, y, z + 1, waterId_);
        // Rim wall on top of the 5x5 ring.
        for (int dx = -2; dx <= 2; ++dx)
            for (int dz = -2; dz <= 2; ++dz) {
                if (dx != -2 && dx != 2 && dz != -2 && dz != 2) continue;
                world.setBlock(x + dx, y + 1, z + dz, sandstoneId_);
            }
        // Slabs on the four cardinal edges.
        world.setBlock(x + 2, y + 1, z, slabId_);
        world.setBlock(x - 2, y + 1, z, slabId_);
        world.setBlock(x, y + 1, z + 2, slabId_);
        world.setBlock(x, y + 1, z - 2, slabId_);
        // Slab roof 3x3 minus center pillar.
        for (int dx = -1; dx <= 1; ++dx)
            for (int dz = -1; dz <= 1; ++dz)
                world.setBlock(x + dx, y + 4, z + dz,
                               dx == 0 && dz == 0 ? sandstoneId_ : slabId_);
        // Corner pillars.
        for (int i = 1; i <= 3; ++i) {
            world.setBlock(x - 1, y + i, z - 1, sandstoneId_);
            world.setBlock(x - 1, y + i, z + 1, sandstoneId_);
            world.setBlock(x + 1, y + i, z - 1, sandstoneId_);
            world.setBlock(x + 1, y + i, z + 1, sandstoneId_);
        }
        return true;
    }
private:
    const std::uint16_t sandstoneId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:sandstone", {}));
    const std::uint16_t slabId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:sandstone_slab",
                               {{"type", "bottom"}}));
    const std::uint16_t waterId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:water", {}));
};

// ---- DungeonFeature (Java DungeonFeature / monster_room) ----
class DungeonFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig&) const override {
        const int x = pos.getX(), y = pos.getY(), z = pos.getZ();
        const int j = random.nextInt(2) + 2;   // x radius
        const int o = random.nextInt(2) + 2;   // z radius
        const int k = -j - 1, l = j + 1;
        const int p = -o - 1, q = o + 1;
        // Validate: solid floor (y-1) and ceiling (y+4); count air
        // doorway candidates on the y=0 plane edges.
        int doors = 0;
        for (int s = k; s <= l; ++s)
            for (int t = -1; t <= 4; ++t)
                for (int u = p; u <= q; ++u) {
                    const bool solid = block::Blocks::fromRawId(
                        world.getBlock(x + s, y + t, z + u)).solid;
                    if ((t == -1 || t == 4) && !solid) return false;
                    const bool edge = (s == k || s == l || u == p ||
                                       u == q);
                    if (!edge && t == 0 &&
                        isAirBlock(world.getBlock(x + s, y, z + u)) &&
                        isAirBlock(world.getBlock(x + s, y + 1, z + u)))
                        ++doors;
                }
        if (doors < 1 || doors > 5) return false;
        // Carve: shell -> cobble/mossy, interior -> air.
        for (int s = k; s <= l; ++s)
            for (int t = 3; t >= -1; --t)
                for (int u = p; u <= q; ++u) {
                    const int bx = x + s, by = y + t, bz = z + u;
                    const bool shell = (s == k || t == -1 || u == p ||
                                        s == l || t == 4 || u == q);
                    const auto& b =
                        block::Blocks::fromRawId(world.getBlock(bx, by, bz));
                    if (shell) {
                        if (by >= 0 && !block::Blocks::fromRawId(
                                world.getBlock(bx, by - 1, bz)).solid) {
                            world.setBlock(bx, by, bz, airId_);
                            continue;
                        }
                        if (!b.solid ||
                            b.name == "minecraft:chest") continue;
                        if (t == -1 && random.nextInt(4) != 0) {
                            world.setBlock(bx, by, bz, mossyId_);
                        } else {
                            world.setBlock(bx, by, bz, cobbleId_);
                        }
                    } else if (b.name != "minecraft:chest" &&
                               b.name != "minecraft:spawner") {
                        world.setBlock(bx, by, bz, airId_);
                    }
                }
        // Up to 2 chests embedded in a wall (exactly one solid neighbor).
        for (int s = 0; s < 2; ++s)
            for (int t = 0; t < 3; ++t) {
                const int cx = x + random.nextInt(j * 2 + 1) - j;
                const int cz = z + random.nextInt(o * 2 + 1) - o;
                if (!isAirBlock(world.getBlock(cx, y, cz))) continue;
                int solidSides = 0;
                static const int DX[4] = {1, -1, 0, 0};
                static const int DZ[4] = {0, 0, 1, -1};
                for (int d = 0; d < 4; ++d)
                    if (block::Blocks::fromRawId(world.getBlock(
                            cx + DX[d], y, cz + DZ[d])).solid)
                        ++solidSides;
                if (solidSides != 1) continue;
                world.setBlock(cx, y, cz, chestId_);
                break;
            }
        // Spawner at the decorator pos.
        static const char* kMobs[3] = {"zombie", "skeleton", "spider"};
        const char* mob = kMobs[random.nextInt(3)];
        world.setBlock(x, y, z,
            static_cast<std::uint16_t>(block::Blocks::stateId(
                "minecraft:spawner", {{"mob", mob}})));
        return true;
    }
private:
    const std::uint16_t cobbleId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:cobblestone", {}));
    const std::uint16_t mossyId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:mossy_cobblestone", {}));
    const std::uint16_t chestId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:chest", {}));
    const std::uint16_t airId_ = 0;
};

// ---- CoralFeature family (Java CoralFeature + Claw/Mushroom/Tree) ----
namespace {

const char* kCoralBlocks[5] = {
    "minecraft:tube_coral_block", "minecraft:brain_coral_block",
    "minecraft:bubble_coral_block", "minecraft:fire_coral_block",
    "minecraft:horn_coral_block"};
const char* kCorals[5] = {
    "minecraft:tube_coral", "minecraft:brain_coral",
    "minecraft:bubble_coral", "minecraft:fire_coral",
    "minecraft:horn_coral"};
const char* kWallCorals[5] = {
    "minecraft:tube_coral_wall_fan", "minecraft:brain_coral_wall_fan",
    "minecraft:bubble_coral_wall_fan", "minecraft:fire_coral_wall_fan",
    "minecraft:horn_coral_wall_fan"};

bool isCoralName(const std::string& n) {
    return n.find("coral") != std::string::npos &&
           n.find("_block") == std::string::npos &&
           n.find("wall_fan") == std::string::npos &&
           n.find("dead_") == std::string::npos;
}
bool isWaterOrCoral(std::uint16_t id) {
    return isWaterBlock(id) || isCoralName(
        block::Blocks::fromRawId(id).name);
}

// Horizontal direction helpers (Java Direction.Type.HORIZONTAL order:
// north, east, south, west -> we use 0=N,1=E,2=S,3=W).
struct HDir { int dx, dz; };
const HDir kHDirs[4] = {{0,-1},{1,0},{0,1},{-1,0}};
int rotateCW(int d) { return (d + 1) & 3; }
int rotateCCW(int d) { return (d + 3) & 3; }
const char* kDirNames[4] = {"north", "east", "south", "west"};

} // namespace

template <int KIND>
class CoralFeatureImplT final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig&) const override {
        const std::uint16_t coralBlock = static_cast<std::uint16_t>(
            block::Blocks::stateId(kCoralBlocks[random.nextInt(5)], {}));
        return spawnCoral(world, random, pos.getX(), pos.getY(),
                          pos.getZ(), coralBlock);
    }
private:
    // Java spawnCoralPiece.
    bool spawnCoralPiece(FeatureWorld& world, Random& random, int x,
                         int y, int z, std::uint16_t state) const {
        const std::uint16_t here = world.getBlock(x, y, z);
        const std::uint16_t above = world.getBlock(x, y + 1, z);
        if ((!isWaterBlock(here) && !isCoralName(
                 block::Blocks::fromRawId(here).name)) ||
            !isWaterBlock(above))
            return false;
        world.setBlock(x, y, z, state);
        if (random.nextFloat() < 0.25f) {
            world.setBlock(x, y + 1, z,
                static_cast<std::uint16_t>(block::Blocks::stateId(
                    kCorals[random.nextInt(5)], {})));
        } else if (random.nextFloat() < 0.05f) {
            world.setBlock(x, y + 1, z,
                static_cast<std::uint16_t>(block::Blocks::stateId(
                    "minecraft:sea_pickle",
                    {{"pickles",
                      std::to_string(random.nextInt(4) + 1)}})));
        }
        for (int d = 0; d < 4; ++d) {
            if (random.nextFloat() >= 0.2f) continue;
            const int bx = x + kHDirs[d].dx, bz = z + kHDirs[d].dz;
            if (!isWaterBlock(world.getBlock(bx, y, bz))) continue;
            world.setBlock(bx, y, bz,
                static_cast<std::uint16_t>(block::Blocks::stateId(
                    kWallCorals[random.nextInt(5)],
                    {{"facing", kDirNames[d]}})));
        }
        return true;
    }

    bool spawnCoral(FeatureWorld& world, Random& random, int x, int y,
                    int z, std::uint16_t state) const {
        if (KIND == 2) {  // CoralTreeFeature
            int height = random.nextInt(3) + 1;
            for (int i = 0; i < height; ++i) {
                if (!spawnCoralPiece(world, random, x, y, z, state))
                    return true;
                ++y;
            }
            int branches = random.nextInt(3) + 2;
            int dirs[4] = {0, 1, 2, 3};
            for (int i = 3; i > 0; --i) {
                const int j = random.nextInt(i + 1);
                std::swap(dirs[i], dirs[j]);
            }
            for (int b = 0; b < branches; ++b) {
                const int d = dirs[b];
                int bx = x + kHDirs[d].dx, by = y, bz = z + kHDirs[d].dz;
                int len = random.nextInt(5) + 2, m = 0;
                for (int n = 0; n < len &&
                     spawnCoralPiece(world, random, bx, by, bz, state);
                     ++n) {
                    ++by;
                    if (n != 0 && (++m < 2 || random.nextFloat() >= 0.25f))
                        continue;
                    bx += kHDirs[d].dx; bz += kHDirs[d].dz;
                    m = 0;
                }
            }
            return true;
        }
        if (!spawnCoralPiece(world, random, x, y, z, state))
            return false;
        if (KIND == 1) {  // CoralMushroomFeature
            const int i = random.nextInt(3) + 3;
            const int j = random.nextInt(3) + 3;
            const int k = random.nextInt(3) + 3;
            const int l = random.nextInt(3) + 1;
            for (int m = 0; m <= j; ++m)
                for (int n = 0; n <= i; ++n)
                    for (int o = 0; o <= k; ++o) {
                        const int mx = x + m, my = y + n - l, mz = z + o;
                        const bool shell =
                            (m != 0 && m != j || n != 0 && n != i) &&
                            (o != 0 && o != k || n != 0 && n != i) &&
                            (m != 0 && m != j || o != 0 && o != k) &&
                            (m == 0 || m == j || n == 0 || n == i ||
                             o == 0 || o == k);
                        if (shell && random.nextFloat() >= 0.1f)
                            spawnCoralPiece(world, random, mx, my, mz,
                                            state);
                    }
            return true;
        }
        // CoralClawFeature.
        const int dir = random.nextInt(4);
        const int count = random.nextInt(2) + 2;
        int dirs[3];
        dirs[0] = dir; dirs[1] = rotateCW(dir); dirs[2] = rotateCCW(dir);
        for (int i = 2; i > 0; --i) {
            const int j = random.nextInt(i + 1);
            std::swap(dirs[i], dirs[j]);
        }
        for (int b = 0; b < count; ++b) {
            const int d2 = dirs[b];
            int bx = x + kHDirs[d2].dx, bz = z + kHDirs[d2].dz;
            int by = y;
            int stepDir, steps;
            if (d2 == dir) {
                stepDir = dir;
                steps = random.nextInt(3) + 2;
            } else {
                ++by;
                stepDir = random.nextBoolean() ? d2 : 3;  // dir or UP(3)
                steps = random.nextInt(3) + 3;
            }
            const int j = random.nextInt(2) + 1;
            for (int l = 0; l < j &&
                 spawnCoralPiece(world, random, bx, by, bz, state); ++l) {
                if (stepDir == 3) ++by;
                else { bx += kHDirs[stepDir].dx; bz += kHDirs[stepDir].dz; }
            }
            if (stepDir == 3) --by; else { bx -= kHDirs[stepDir].dx;
                                           bz -= kHDirs[stepDir].dz; }
            ++by;
            for (int l = 0; l < steps; ++l) {
                bx += kHDirs[dir].dx; bz += kHDirs[dir].dz;
                if (!spawnCoralPiece(world, random, bx, by, bz, state))
                    break;
                if (random.nextFloat() < 0.25f) ++by;
            }
        }
        return true;
    }
};

using CoralClawFeatureImpl = CoralFeatureImplT<0>;
using CoralMushroomFeatureImpl = CoralFeatureImplT<1>;
using CoralTreeFeatureImpl = CoralFeatureImplT<2>;

// ---- IcebergFeature (Java IcebergFeature) ----
class IcebergFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c =
            static_cast<const SingleStateFeatureConfig&>(config);
        const int x = pos.getX(), z = pos.getZ();
        const int baseY = world.seaLevel();
        const bool snowCaps = random.nextDouble() > 0.7;   // bl
        const double angle = random.nextDouble() * 2.0 * M_PI;  // d
        const int i = 11 - random.nextInt(5);              // base radius
        const int j = 3 + random.nextInt(3);               // height param
        const bool big = random.nextDouble() > 0.7;        // bl2
        const int k = 11;
        int l = big ? random.nextInt(6) + 6 : random.nextInt(15) + 3;
        if (!big && random.nextDouble() > 0.9)
            l += random.nextInt(19) + 7;
        const int m = std::min(l + random.nextInt(11), 18);
        const int n2 = std::min(l + random.nextInt(7) - random.nextInt(5),
                                11);
        const int o = big ? i : 11;
        // Above-water dome.
        for (int p = -o; p < o; ++p)
            for (int q = -o; q < o; ++q)
                for (int r = 0; r < l; ++r) {
                    const int s = big ? radiusDet(l, n2, r)
                                     : radiusRnd(random, r, l, n2);
                    if (!big && p >= s) continue;
                    placeCell(world, random, x, baseY, z, l, p, r, q, s,
                              o, big, j, angle, snowCaps, c.state);
                }
        cleanup(world, x, baseY, z, n2, l, big, i);
        // Below-water keel.
        for (int p = -o; p < o; ++p)
            for (int q = -o; q < o; ++q)
                for (int r = -1; r > -m; --r) {
                    const int s = big
                        ? static_cast<int>(std::ceil(
                            o * (1.0f - static_cast<float>(r * r) /
                                     (m * 8.0f))))
                        : o;
                    const int t = radiusBot(random, -r, m, n2);
                    if (p >= t) continue;
                    placeCell(world, random, x, baseY, z, m, p, r, q, t,
                              s, big, j, angle, snowCaps, c.state);
                }
        const bool doArm = big ? random.nextDouble() > 0.1
                               : random.nextDouble() > 0.7;
        if (doArm)
            carveArm(world, random, x, baseY, z, n2, l, big, i, angle, j);
        return true;
    }
private:
    // method_13417 — deterministic dome radius.
    static int radiusDet(int j, int k, int i) {
        const float g = (1.0f - static_cast<float>(i * i) /
                         static_cast<float>(j)) * k;
        return static_cast<int>(std::ceil(g / 2.0f));
    }
    // method_13419 — randomized dome radius.
    static int radiusRnd(Random& random, int i, int j, int k) {
        const float f = 3.5f - random.nextFloat();
        float g = (1.0f - static_cast<float>(i * i) /
                   (static_cast<float>(j) * f)) * k;
        if (j > 15 + random.nextInt(5)) {
            const int l = i < 3 + random.nextInt(6) ? i / 2 : i;
            g = (1.0f - static_cast<float>(l) /
                 (static_cast<float>(j) * f * 0.4f)) * k;
        }
        return static_cast<int>(std::ceil(g / 2.0f));
    }
    // method_13427 — keel radius.
    static int radiusBot(Random& random, int i, int j, int k) {
        const float f = 1.0f + random.nextFloat() / 2.0f;
        const float g = (1.0f - static_cast<float>(i) /
                         (static_cast<float>(j) * f)) * k;
        return static_cast<int>(std::ceil(g / 2.0f));
    }
    // method_13416 — effective height for the ellipse test.
    static int effHeight(int i, int j, int k) {
        int l = k;
        if (i > 0 && j - i <= 3) l -= 4 - (j - i);
        return l;
    }
    // method_13421 — random falloff field.
    static double fieldRnd(int i, int j, int k, Random& random) {
        const float f = 10.0f *
            std::min(0.8f, std::max(0.2f, random.nextFloat())) / k;
        return f + (i * i) + (j * j) - static_cast<double>(k * k);
    }
    // method_13424 — rotated ellipse field (returns <0 inside).
    static double fieldEllipse(int i, int j, int px, int pz, int k,
                               int l, double angle) {
        const double rx = i - px, rz = j - pz;
        const double ex = (rx * std::cos(angle) - rz * std::sin(angle)) / k;
        const double ez = (rx * std::sin(angle) + rz * std::cos(angle)) / l;
        return ex * ex + ez * ez - 1.0;
    }
    static bool snowyOrIcy(std::uint16_t id) {
        const auto& n = block::Blocks::fromRawId(id).name;
        return n == "minecraft:packed_ice" || n == "minecraft:snow_block" ||
               n == "minecraft:blue_ice";
    }
    static bool isAirSnowIceWater(std::uint16_t id) {
        if (isAirBlock(id) || snowyOrIcy(id)) return true;
        const auto& n = block::Blocks::fromRawId(id).name;
        return n == "minecraft:snow" || n == "minecraft:ice" ||
               n == "minecraft:water";
    }

    // method_13425 — place one iceberg cell (snow cap or ice state).
    void placeCellAt(FeatureWorld& world, Random& random, int x, int y,
                     int z, int i, int j, bool big, bool snowCaps,
                     std::uint16_t state) const {
        const std::uint16_t cur = world.getBlock(x, y, z);
        if (!isAirSnowIceWater(cur)) return;
        const bool bl3 = !big || random.nextDouble() > 0.05;
        const int k = big ? 3 : 2;
        const int maxR = std::max(1, j / k);
        if (snowCaps && block::Blocks::fromRawId(cur).name !=
                           "minecraft:water" &&
            static_cast<double>(i) <=
                random.nextInt(maxR) + static_cast<double>(j) * 0.6 &&
            bl3) {
            world.setBlock(x, y, z, snowBlockId_);
        } else {
            world.setBlock(x, y, z, state);
        }
    }

    // method_13426 — field test then placeCellAt.
    void placeCell(FeatureWorld& world, Random& random, int bx, int by,
                   int bz, int i, int j, int k, int l, int m, int n,
                   bool big, int o, double angle, bool snowCaps,
                   std::uint16_t state) const {
        const double e = big
            ? fieldEllipse(j, l, 0, 0, n,
                           effHeight(k, i, o), angle)
            : fieldRnd(j, l, m, random);
        if (e >= 0.0) return;
        const int px = bx + j, py = by + k, pz = bz + l;
        const double f = big ? -0.5 : -(6 + random.nextInt(3));
        if (e > f && random.nextDouble() > 0.9) return;
        placeCellAt(world, random, px, py, pz, i - k, i, big, snowCaps,
                    state);
    }

    // method_13418 — clear floating snow/ice bits.
    void cleanup(FeatureWorld& world, int x, int y, int z, int n2, int j,
                 bool big, int i) const {
        const int l = big ? i : n2 / 2;
        for (int m = -l; m <= l; ++m)
            for (int n = -l; n <= l; ++n)
                for (int o = 0; o <= j; ++o) {
                    const int bx = x + m, by = y + o, bz = z + n;
                    const std::uint16_t id = world.getBlock(bx, by, bz);
                    const bool icy = snowyOrIcy(id);
                    const bool snow = block::Blocks::fromRawId(id).name ==
                                      "minecraft:snow";
                    if (!icy && !snow) continue;
                    const std::uint16_t below =
                        world.getBlock(bx, by - 1, bz);
                    if (isAirBlock(below) ||
                        block::Blocks::fromRawId(below).name ==
                            "minecraft:snow") {
                        world.setBlock(bx, by, bz, airId_);
                        world.setBlock(bx, by + 1, bz, airId_);
                        continue;
                    }
                    if (!icy) continue;
                    int nonIcy = 0;
                    static const int DX[4] = {1,-1,0,0};
                    static const int DZ[4] = {0,0,1,-1};
                    for (int d = 0; d < 4; ++d)
                        if (!snowyOrIcy(world.getBlock(
                                bx + DX[d], by, bz + DZ[d])))
                            ++nonIcy;
                    if (nonIcy < 3) continue;
                    world.setBlock(bx, by, bz, airId_);
                }
    }

    // method_13415 — carve an ice "arm" channel (water or air).
    // (i=radius, j=yOffset, center=(centerX,centerZ) ellipse offset,
    //  k=baseRadius, l=heightParam)
    void carveChannel(FeatureWorld& world, int x, int y, int z, int i,
                      int j, bool asWater, double angle, int centerX,
                      int centerZ, int k, int l) const {
        const int m = i + 1 + k / 3;
        const int n = std::min(i - 3, 3) + l / 2 - 1;
        for (int o = -m; o < m; ++o)
            for (int p = -m; p < m; ++p) {
                const double e =
                    fieldEllipse(o, p, centerX, centerZ, m, n, angle);
                if (e >= 0.0) continue;
                const int cx = x + o, cy = y + j, cz = z + p;
                const std::uint16_t id = world.getBlock(cx, cy, cz);
                if (!snowyOrIcy(id) &&
                    block::Blocks::fromRawId(id).name != "minecraft:snow")
                    continue;
                if (asWater) {
                    world.setBlock(cx, cy, cz, waterId_);
                } else {
                    world.setBlock(cx, cy, cz, airId_);
                    if (block::Blocks::fromRawId(
                            world.getBlock(cx, cy + 1, cz)).name ==
                        "minecraft:snow")
                        world.setBlock(cx, cy + 1, cz, airId_);
                }
            }
    }

    // method_13428 — the iceberg "arm" (channel carved through ice).
    void carveArm(FeatureWorld& world, Random& random, int x, int y,
                  int z, int n2, int l, bool big, int i, double angle,
                  int j) const {
        int mx = random.nextBoolean() ? -1 : 1;
        int mz = random.nextBoolean() ? -1 : 1;
        int ox = random.nextInt(std::max(n2 / 2 - 2, 1));
        if (random.nextBoolean())
            ox = n2 / 2 + 1 -
                 random.nextInt(std::max(n2 - n2 / 2 - 1, 1));
        int oz = random.nextInt(std::max(n2 / 2 - 2, 1));
        if (random.nextBoolean())
            oz = n2 / 2 + 1 -
                 random.nextInt(std::max(n2 - n2 / 2 - 1, 1));
        if (big) ox = oz = random.nextInt(std::max(i - 5, 1));
        const double armAngle = big
            ? angle + 1.5707963267948966
            : random.nextDouble() * 2.0 * M_PI;
        const int offX = mx * ox, offZ = mz * oz;
        for (int q = 0; q < l - 3; ++q) {
            const int r = radiusRnd(random, q, l, n2);
            carveChannel(world, x, y, z, r, q, false, armAngle,
                         offX, offZ, i, j);
        }
        for (int q = -1; q > -l + random.nextInt(5); --q) {
            const int r = radiusBot(random, -q, l, n2);
            carveChannel(world, x, y, z, r, q, true, armAngle,
                         offX, offZ, i, j);
        }
    }

    const std::uint16_t airId_ = 0;
    const std::uint16_t snowBlockId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:snow_block", {}));
    const std::uint16_t waterId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:water", {}));
};

// ---- BonusChestFeature (Java BonusChestFeature) ----
// Shuffle the chunk's columns and place a loot chest + torches at the
// first valid surface spot. Loot-table population is not wired.
class BonusChestFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig&) const override {
        int xs[16], zs[16];
        for (int i = 0; i < 16; ++i) { xs[i] = i; zs[i] = i; }
        for (int i = 15; i > 0; --i) {
            const int j = random.nextInt(i + 1);
            std::swap(xs[i], xs[j]); std::swap(zs[i], zs[j]);
        }
        static const int kDX[4] = {1, -1, 0, 0};
        static const int kDZ[4] = {0, 0, 1, -1};
        for (int xi = 0; xi < 16; ++xi)
            for (int zi = 0; zi < 16; ++zi) {
                const int x = pos.getX() + xs[xi];
                const int z = pos.getZ() + zs[zi];
                const int y = world.topY(
                    HeightmapKind::MOTION_BLOCKING_NO_LEAVES, x, z);
                if (!isAirBlock(world.getBlock(x, y, z)) &&
                    block::Blocks::fromRawId(world.getBlock(x, y, z))
                            .solid)
                    continue;
                world.setBlock(x, y, z, chestId_);
                for (int d = 0; d < 4; ++d) {
                    const int tx = x + kDX[d], tz = z + kDZ[d];
                    if (isAirBlock(world.getBlock(tx, y, tz)) &&
                        block::Blocks::fromRawId(
                            world.getBlock(tx, y - 1, tz)).solid)
                        world.setBlock(tx, y, tz, torchId_);
                }
                return true;
            }
        return false;
    }
private:
    const std::uint16_t chestId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:chest", {}));
    const std::uint16_t torchId_ = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:torch",
                               {{"facing", "up"}}));
};

// ---- Selector features (RandomFeature / RandomRandomFeature /
// SimpleRandomFeature) ----
class RandomFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c = static_cast<const RandomFeatureConfig&>(config);
        for (const auto& e : c.features)
            if (random.nextFloat() < e.first)
                return e.second.generate(world, random, pos);
        return c.defaultFeature.generate(world, random, pos);
    }
};
class RandomRandomFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c =
            static_cast<const RandomRandomFeatureConfig&>(config);
        if (c.features.empty()) return false;
        const int n = random.nextInt(5) - 3 + c.count;
        for (int i = 0; i < n; ++i) {
            const auto& f = c.features[
                random.nextInt(static_cast<int>(c.features.size()))];
            f.generate(world, random, pos);
        }
        return true;
    }
};
class SimpleRandomFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random& random,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c =
            static_cast<const SimpleRandomFeatureConfig&>(config);
        if (c.features.empty()) return false;
        return c.features[random.nextInt(
            static_cast<int>(c.features.size()))]
            .generate(world, random, pos);
    }
};

// ---- SimpleBlockFeature (Java SimpleBlockFeature) ----
class SimpleBlockFeatureImpl final : public Feature {
public:
    bool generate(FeatureWorld& world, Random&,
                  const Math::BlockPos& pos,
                  const FeatureConfig& config) const override {
        const auto& c =
            static_cast<const SimpleBlockFeatureConfig&>(config);
        const std::string& below = block::Blocks::fromRawId(
            world.getBlock(pos.getX(), pos.getY() - 1, pos.getZ())).name;
        const std::string& here = block::Blocks::fromRawId(
            world.getBlock(pos.getX(), pos.getY(), pos.getZ())).name;
        const std::string& above = block::Blocks::fromRawId(
            world.getBlock(pos.getX(), pos.getY() + 1, pos.getZ())).name;
        if (belowNameIn(c.placeOn, below) &&
            belowNameIn(c.placeIn, here) &&
            belowNameIn(c.placeUnder, above)) {
            world.setBlock(pos.getX(), pos.getY(), pos.getZ(), c.toPlace);
            return true;
        }
        return false;
    }
};

const LakeFeatureImpl kLakeFeature;
const FreezeTopLayerFeatureImpl kFreezeTopLayerFeature;
const RandomPatchFeatureImpl kRandomPatchFeature;
const SeaPickleFeatureImpl kSeaPickleFeature;
const SeagrassFeatureImpl kSeagrassFeature;
const IcePatchFeatureImpl kIcePatchFeature;
const IceSpikeFeatureImpl kIceSpikeFeature;
const SimpleBlockFeatureImpl kSimpleBlockFeature;
const VinesFeatureImpl kVinesFeature;
const SpringFeatureImpl kSpringFeature;
const HugeMushroomFeatureImpl kHugeMushroomFeature;
const RandomBooleanFeatureImpl kRandomBooleanFeature;
const BambooFeatureImpl kBambooFeature;
const KelpFeatureImpl kKelpFeature;
const BlueIceFeatureImpl kBlueIceFeature;
const FillLayerFeatureImpl kFillLayerFeature;
const ForestRockFeatureImpl kForestRockFeature;
const DesertWellFeatureImpl kDesertWellFeature;
const DungeonFeatureImpl kDungeonFeature;
const RandomFeatureImpl kRandomFeature;
const RandomRandomFeatureImpl kRandomRandomFeature;
const SimpleRandomFeatureImpl kSimpleRandomFeature;
const CoralClawFeatureImpl kCoralClawFeature;
const CoralMushroomFeatureImpl kCoralMushroomFeature;
const CoralTreeFeatureImpl kCoralTreeFeature;
const IcebergFeatureImpl kIcebergFeature;
const BonusChestFeatureImpl kBonusChestFeature;
const OreFeatureImpl kOreFeature;
const DiskFeatureImpl kDiskFeature;
const EmeraldOreFeatureImpl kEmeraldOreFeature;

} // namespace

// ---- FeatureWorld block-material predicates -------------------------
// Java Material/Block predicates used by LakeFeature, OreFeature,
// DiskFeature and the decorator placements.
bool isAirBlock(std::uint16_t id) {
    if (id == 0) return true;
    const auto& name = block::Blocks::fromRawId(id).name;
    return name == "minecraft:air" || name == "minecraft:cave_air" ||
           name == "minecraft:void_air";
}

bool isFluidBlock(std::uint16_t id) {
    return id != 0 && block::Blocks::fromRawId(id).fluid;
}

bool isSolidBlock(std::uint16_t id) {
    // Java Material.isSolid() — full blocks; fluids/plants are not solid.
    return id != 0 && block::Blocks::fromRawId(id).solid;
}

bool isNaturalDirtBlock(std::uint16_t id) {
    const auto& name = block::Blocks::fromRawId(id).name;
    return name == "minecraft:dirt" || name == "minecraft:coarse_dirt" ||
           name == "minecraft:podzol";
}

bool isNaturalStoneBlock(std::uint16_t id) {
    const auto& name = block::Blocks::fromRawId(id).name;
    return name == "minecraft:stone" || name == "minecraft:granite" ||
           name == "minecraft:diorite" || name == "minecraft:andesite";
}

bool isWaterBlock(std::uint16_t id) {
    return id != 0 && block::Blocks::fromRawId(id).fluid &&
           block::Blocks::fromRawId(id).name == "minecraft:water";
}

// Java Feature registry lookup — only the features VanillaFeatures.cpp
// references are exposed; unknown names return nullptr and are skipped.
const Feature* featureByName(const std::string& name) {
    if (name == "lake")         return &kLakeFeature;
    if (name == "ore")          return &kOreFeature;
    if (name == "disk")         return &kDiskFeature;
    if (name == "emerald_ore")  return &kEmeraldOreFeature;
    if (name == "tree")         return treeFeature();
    if (name == "freeze_top_layer") return &kFreezeTopLayerFeature;
    if (name == "random_patch")   return &kRandomPatchFeature;
    if (name == "sea_pickle")     return &kSeaPickleFeature;
    if (name == "seagrass")       return &kSeagrassFeature;
    if (name == "ice_patch")      return &kIcePatchFeature;
    if (name == "ice_spike")      return &kIceSpikeFeature;
    if (name == "simple_block")   return &kSimpleBlockFeature;
    if (name == "vines")          return &kVinesFeature;
    if (name == "spring_feature") return &kSpringFeature;
    if (name == "huge_red_mushroom")   return &kHugeMushroomFeature;
    if (name == "huge_brown_mushroom") return &kHugeMushroomFeature;
    if (name == "random_boolean_selector") return &kRandomBooleanFeature;
    if (name == "bamboo")         return &kBambooFeature;
    if (name == "kelp")           return &kKelpFeature;
    if (name == "blue_ice")       return &kBlueIceFeature;
    if (name == "fill_layer")     return &kFillLayerFeature;
    if (name == "forest_rock")    return &kForestRockFeature;
    if (name == "desert_well")    return &kDesertWellFeature;
    if (name == "monster_room")   return &kDungeonFeature;
    if (name == "random_selector") return &kRandomFeature;
    if (name == "random_random_selector") return &kRandomRandomFeature;
    if (name == "simple_random_selector") return &kSimpleRandomFeature;
    if (name == "coral_claw")    return &kCoralClawFeature;
    if (name == "coral_mushroom") return &kCoralMushroomFeature;
    if (name == "coral_tree")    return &kCoralTreeFeature;
    if (name == "iceberg")       return &kIcebergFeature;
    if (name == "bonus_chest")   return &kBonusChestFeature;
    if (name == "decorated")    return &DECORATED_FEATURE;
    return nullptr;
}

// DecoratedFeature::generate — decorator over the inner configured
// feature (net.minecraft.world.gen.feature.DecoratedFeature).
bool DecoratedFeature::generate(FeatureWorld& world, Random& random,
                                const Math::BlockPos& pos,
                                const FeatureConfig& config) const {
    const auto& cfg = static_cast<const DecoratedFeatureConfig&>(config);
    return cfg.decorator.generate(world, random, pos, cfg.feature);
}

const DecoratedFeature DECORATED_FEATURE;

} // namespace world::gen::feature
