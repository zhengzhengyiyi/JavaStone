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
#include <memory>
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

const LakeFeatureImpl kLakeFeature;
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
