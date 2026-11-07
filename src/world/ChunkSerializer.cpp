#include "world/ChunkSerializer.h"

#include "block/Blocks.h"
#include "util/Random.h"
#include "util/noise/NoiseSampler.h"
#include "world/Heightmap.h"
#include "world/gen/BiomeRegistry.h"
#include "world/structure/StructureManager.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace world {
namespace {

using OPN = util::noise::OctavePerlinNoiseSampler;
using PN  = util::noise::PerlinNoiseSampler;

// Java MathHelper.clamp
static double clamp(double v, double lo, double hi) {
    return v < lo ? lo : v > hi ? hi : v;
}
// Java MathHelper.clampedLerp(a, b, t) = clamp(t,0,1) lerp between a and b
static double clampedLerp(double a, double b, double t) {
    if (t <= 0.0) return a;
    if (t >= 1.0) return b;
    return a + t * (b - a);
}

// ============================================================
// Overworld noise constants  (OverworldChunkGenerator.java)
//
// SurfaceChunkGenerator is called with (vertNoise=4, horizNoise=8)
// but the constructor SWAPS them, so:
//   verticalNoiseResolution   = 8  (blocks per vertical cell)
//   horizontalNoiseResolution = 4  (blocks per horizontal cell)
//   noiseSizeX = 16 / 4 = 4
//   noiseSizeY = 256 / 8 = 32
//   noiseSizeZ = 16 / 4 = 4
// ============================================================
constexpr int HRES = 4;     // horizontal noise resolution
constexpr int VRES = 8;     // vertical noise resolution
constexpr int NSX  = 4;     // noiseSizeX (cells per 16-block chunk X)
constexpr int NSY  = 32;    // noiseSizeY (cells per 256-block height)
constexpr int NSZ  = 4;     // noiseSizeZ

constexpr int SEA_LEVEL = 63;

// sampleNoiseColumn parameters from OverworldChunkGenerator.sampleNoiseColumn
constexpr double D_XZ      = 684.412;
constexpr double D_Y       = 684.412;
constexpr double D_XZ_SEL  = 8.555149841308594;
constexpr double D_Y_SEL   = 4.277574920654297;
constexpr int    TOP_FADE_J = -10;   // j param: target density above fade
constexpr int    TOP_FADE_I = 3;     // i param: fade width in cells

// ============================================================
// Biome weight table  (OverworldChunkGenerator.BIOME_WEIGHT_TABLE)
// w[i+2 + (j+2)*5] = 10 / sqrt(i^2 + j^2 + 0.2)
// ============================================================
static const std::array<float, 25> BIOME_WEIGHTS = [](){
    std::array<float, 25> w{};
    for (int i = -2; i <= 2; ++i)
        for (int j = -2; j <= 2; ++j)
            w[(i+2) + (j+2)*5] = 10.0f / std::sqrt(float(i*i + j*j) + 0.2f);
    return w;
}();

// ============================================================
// Terrain noise sampler bundle.
//
// Replicates the exact seeding sequence used by generateBlockVolume:
//   Random(seed) → 4 biome OPNs(2)
//   Random(seed) → consume(2620) → depthSampler(16) → noiseA(16)
//                → noiseB(16) → noiseC(8) → surfDepth(4)
// Shared with terrainSurfaceY so structure anchors sample the same
// deterministic terrain field regardless of which chunk generates.
// ============================================================
struct TerrainSamplers {
    Random biomeRng;
    Random terrainRng;
    OPN tN, rN, cN, eN;
    OPN depthSampler, noiseA, noiseB, noiseC, surfDepth;

    explicit TerrainSamplers(std::int64_t seed)
        : biomeRng(seed),
          terrainRng(preparedTerrainRandom(seed)),
          tN(biomeRng, 2), rN(biomeRng, 2), cN(biomeRng, 2), eN(biomeRng, 2),
          depthSampler(terrainRng, 16),
          noiseA(terrainRng, 16), noiseB(terrainRng, 16),
          noiseC(terrainRng, 8), surfDepth(terrainRng, 4) {}

    static Random preparedTerrainRandom(std::int64_t seed) {
        Random r(seed);
        for (int i = 0; i < 2620; ++i) r.next(1);
        return r;
    }
};

// ============================================================
// Biome lookup  (at block-scale coordinates)
// ============================================================
const gen::BiomeDefinition& biomeAt(
        OPN& tN, OPN& rN, OPN& cN, OPN& eN, int wx, int wz) {
    const double t = tN.sample(wx*0.004, 0.0,  wz*0.004);
    const double r = rN.sample(wx*0.004, 8.0,  wz*0.004);
    const double c = cN.sample(wx*0.0025,16.0, wz*0.0025);
    const double e = eN.sample(wx*0.008, 32.0, wz*0.008);
    const std::uint32_t v = static_cast<std::uint32_t>(wx*73428767 ^ wz*912367);
    return gen::BiomeRegistry::selectOverworld(t, r, c, e, v);
}

// ============================================================
// OverworldChunkGenerator.computeNoiseFalloff  (exact Java formula)
//   e = (y - (8.5 + depth*8.5/8*4)) * 12 * 128/256 / scale
//   if (e < 0) e *= 4
// ============================================================
static double computeNoiseFalloff(double depth, double scale, int y) {
    if (scale < 1e-5) scale = 1e-5;
    double e = (static_cast<double>(y) - (8.5 + depth * (8.5 / 8.0) * 4.0))
               * 12.0 * 128.0 / 256.0 / scale;
    if (e < 0.0) e *= 4.0;
    return e;
}

// ============================================================
// OverworldChunkGenerator.computeNoiseRange  (exact Java)
// x, z are in noise-column units (1 unit = HRES blocks).
// Returns {depth, scale}.
// ============================================================
struct NoiseRange { double depth; double scale; };

static NoiseRange computeNoiseRange(
        OPN& tN, OPN& rN, OPN& cN, OPN& eN, OPN& depthSampler,
        int noiseX, int noiseZ) {
    float wScale = 0, wDepth = 0, wTotal = 0;
    const float centerDepth =
        biomeAt(tN, rN, cN, eN, noiseX*HRES, noiseZ*HRES).baseHeight;

    for (int k = -2; k <= 2; ++k) {
        for (int l = -2; l <= 2; ++l) {
            const gen::BiomeDefinition& b =
                biomeAt(tN, rN, cN, eN, (noiseX+k)*HRES, (noiseZ+l)*HRES);
            float m = b.baseHeight;
            float n = b.heightVariation;
            float o = BIOME_WEIGHTS[(k+2)+(l+2)*5] / (m + 2.0f);
            if (b.baseHeight > centerDepth) o /= 2.0f;
            wScale += n * o;
            wDepth += m * o;
            wTotal += o;
        }
    }
    wScale /= wTotal;
    wDepth /= wTotal;
    wScale = wScale * 0.9f + 0.1f;
    wDepth = (wDepth * 4.0f - 1.0f) / 8.0f;

    // private sampleNoise(x, z) in OverworldChunkGenerator
    // Uses bl=true so Y is pinned to 0 (eliminates vertical variation)
    double d = depthSampler.sample(noiseX * 200.0, 10.0, noiseZ * 200.0,
                                   1.0, 0.0, true) / 8000.0;
    if (d < 0.0) d = -d * 0.3;
    d = d * 3.0 - 2.0;
    if (d < 0.0) d /= 28.0; else { if (d > 1.0) d = 1.0; d /= 40.0; }

    return { static_cast<double>(wDepth) + d, static_cast<double>(wScale) };
}

// ============================================================
// SurfaceChunkGenerator.sampleNoise  (exact Java formula)
//
// This is the 3-D density noise. It manually iterates 16 octaves
// of three octave samplers, then combines them.
//
// Parameters match OverworldChunkGenerator.sampleNoiseColumn:
//   d = D_XZ = 684.412   e = D_Y = 684.412
//   f = D_XZ_SEL = 8.555  g = D_Y_SEL = 4.277
// ============================================================
static double sampleNoise3D(OPN& noiseA, OPN& noiseB, OPN& selector,
                             int x, int y, int z) {
    double h = 0.0, iv = 0.0, j = 0.0;
    double k = 1.0;
    for (int l = 0; l < 16; ++l) {
        double m  = OPN::maintainPrecision(x * D_XZ * k);
        double n  = OPN::maintainPrecision(y * D_Y  * k);
        double o  = OPN::maintainPrecision(z * D_XZ * k);
        double p  = D_Y * k;
        if (auto* octave = noiseA.getOctave(l)) h  += octave->sample(m, n, o, p, y * p) / k;
        if (auto* octave = noiseB.getOctave(l)) iv += octave->sample(m, n, o, p, y * p) / k;
        if (l < 8) {
            if (auto* octave = selector.getOctave(l)) j += octave->sample(
                OPN::maintainPrecision(x * D_XZ_SEL * k),
                OPN::maintainPrecision(y * D_Y_SEL  * k),
                OPN::maintainPrecision(z * D_XZ_SEL * k),
                D_Y_SEL * k, y * D_Y_SEL * k
            ) / k;
        }
        k /= 2.0;
    }
    return clampedLerp(h / 512.0, iv / 512.0, (j / 10.0 + 1.0) / 2.0);
}

// ============================================================
// sampleNoiseColumn  (SurfaceChunkGenerator.sampleNoiseColumn)
//
// Fills a column buffer[0..NSY] with density values.
// x, z are noise-column indices.
// ============================================================
static void sampleNoiseColumn(std::vector<double>& buf, int x, int z,
                               OPN& noiseA, OPN& noiseB, OPN& selector,
                               OPN& tN, OPN& rN, OPN& cN, OPN& eN, OPN& depthS) {
    const NoiseRange nr = computeNoiseRange(tN, rN, cN, eN, depthS, x, z);
    const double depth = nr.depth;
    const double scale = nr.scale;

    const double topFadeStart = static_cast<double>(NSY - 4);   // method_16409 = NSY-4 = 28
    const double botFadeEnd   = 0.0;                             // method_16410 = 0

    for (int n = 0; n < NSY + 1; ++n) {
        double o = sampleNoise3D(noiseA, noiseB, selector, x, n, z);
        o -= computeNoiseFalloff(depth, scale, n);

        if (static_cast<double>(n) > topFadeStart) {
            // Fade toward TOP_FADE_J = -10 above cell 28
            o = clampedLerp(o, TOP_FADE_J,
                (static_cast<double>(n) - topFadeStart) / TOP_FADE_I);
        } else if (static_cast<double>(n) < botFadeEnd) {
            // Fade toward -30 below cell 0 (never reached since botFadeEnd=0)
            o = clampedLerp(o, -30.0, (botFadeEnd - n) / (botFadeEnd - 1.0));
        }
        buf[n] = o;
    }
}

// ============================================================
// Block volume types
// ============================================================
using BlockVol = std::vector<std::uint16_t>;

// ============================================================
// Tree IDs
// ============================================================
struct TreeIds {
    std::uint16_t oakLog=0, oakLeaves=0;
    std::uint16_t birchLog=0, birchLeaves=0;
    std::uint16_t spruceLog=0, spruceLeaves=0;
    bool loaded=false;
};
static TreeIds gT;

void loadTreeIds() {
    if (gT.loaded) return;
    auto id=[](const char* n)->std::uint16_t{
        return static_cast<std::uint16_t>(block::Blocks::fromName(n).id);
    };
    gT.oakLog      = id("oak_log");
    gT.oakLeaves   = id("oak_leaves");
    gT.birchLog    = id("birch_log");
    gT.birchLeaves = id("birch_leaves");
    gT.spruceLog   = id("spruce_log");
    gT.spruceLeaves= id("spruce_leaves");
    if (gT.oakLog!=0 && gT.oakLeaves!=0) gT.loaded=true;
}

void setLeaf(BlockVol& B, int x,int y,int z, int W,int D,int minY,int H, std::uint16_t id) {
    if (x<0||x>=W||z<0||z>=D||y<minY||y>=minY+H) return;
    const std::size_t i=(static_cast<std::size_t>(y-minY)*D+z)*W+x;
    if (B[i]==0) B[i]=id;
}
void setLog(BlockVol& B, int x,int y,int z, int W,int D,int minY,int H, std::uint16_t id) {
    if (x<0||x>=W||z<0||z>=D||y<minY||y>=minY+H) return;
    B[(static_cast<std::size_t>(y-minY)*D+z)*W+x]=id;
}

void placeOak(BlockVol& B, Random& rng, int bx,int by,int bz, int W,int D,int minY,int H) {
    if (!gT.loaded) return;
    const int th=4+rng.nextInt(3);
    for (int row=by+th-3; row<=by+th; ++row) {
        const int l=row-(by+th), m=1-l/2;
        for (int dx=-m;dx<=m;++dx)
            for (int dz=-m;dz<=m;++dz) {
                if (std::abs(dx)==m&&std::abs(dz)==m&&(l==0||rng.nextInt(2)==0)) continue;
                setLeaf(B,bx+dx,row,bz+dz,W,D,minY,H,gT.oakLeaves);
            }
    }
    for (int t=0;t<th;++t) setLog(B,bx,by+t,bz,W,D,minY,H,gT.oakLog);
}
void placeBirch(BlockVol& B, Random& rng, int bx,int by,int bz, int W,int D,int minY,int H) {
    if (!gT.loaded) return;
    const std::uint16_t log=gT.birchLog?gT.birchLog:gT.oakLog;
    const std::uint16_t lv =gT.birchLeaves?gT.birchLeaves:gT.oakLeaves;
    const int th=5+rng.nextInt(3);
    for (int row=by+th-3; row<=by+th; ++row) {
        const int l=row-(by+th), m=1-l/2;
        for (int dx=-m;dx<=m;++dx)
            for (int dz=-m;dz<=m;++dz) {
                if (std::abs(dx)==m&&std::abs(dz)==m&&(l==0||rng.nextInt(2)==0)) continue;
                setLeaf(B,bx+dx,row,bz+dz,W,D,minY,H,lv);
            }
    }
    for (int t=0;t<th;++t) setLog(B,bx,by+t,bz,W,D,minY,H,log);
}
void placeSpruce(BlockVol& B, Random& rng, int bx,int by,int bz, int W,int D,int minY,int H) {
    if (!gT.loaded) return;
    const std::uint16_t log=gT.spruceLog?gT.spruceLog:gT.oakLog;
    const std::uint16_t lv =gT.spruceLeaves?gT.spruceLeaves:gT.oakLeaves;
    const int th=6+rng.nextInt(4);
    const int top=by+th;
    for (int row=by+1; row<=top; ++row) {
        const int ft=top-row;
        const int r=(ft==0)?0:(ft<=2)?1:2;
        for (int dx=-r;dx<=r;++dx)
            for (int dz=-r;dz<=r;++dz) {
                if (r==2&&std::abs(dx)==2&&std::abs(dz)==2&&rng.nextInt(2)==0) continue;
                setLeaf(B,bx+dx,row,bz+dz,W,D,minY,H,lv);
            }
    }
    for (int t=0;t<th;++t) setLog(B,bx,by+t,bz,W,D,minY,H,log);
}

// ============================================================
// Cave carving — faithful port of Minecraft's Carver/CaveCarver
// (minecraftsource/net/minecraft/world/gen/carver/).
//
// For every target chunk, carvers run for a 17x17 neighborhood of
// origin chunks (ChunkGenerator.carve iterates j-8..j+8), each seeded
// via ChunkRandom.setStructureSeed(worldSeed, ox, oz). Tunnels are
// random walks that stamp ellipsoids; a region is skipped entirely
// when it contains water (isRegionUncarvable). Carvable blocks are
// alwaysCarvableBlocks plus sand/gravel when not waterlogged.
// y < 11 carves to lava, otherwise air.
// ============================================================
std::uint16_t lavaBlockId() {
    static std::uint16_t id = [] {
        if (block::Blocks::contains("minecraft:lava"))
            return static_cast<std::uint16_t>(block::Blocks::fromName("minecraft:lava").id);
        return static_cast<std::uint16_t>(block::BlockId::WATER);
    }();
    return id;
}

std::uint16_t blockIdOf(const char* name) {
    if (!block::Blocks::contains(name)) return 0;
    return static_cast<std::uint16_t>(block::Blocks::fromName(name).id);
}

// Carver.alwaysCarvableBlocks
const std::unordered_set<std::uint16_t>& alwaysCarvableIds() {
    static const std::unordered_set<std::uint16_t> ids = [] {
        std::unordered_set<std::uint16_t> s;
        const char* names[] = {
            "minecraft:stone", "minecraft:granite", "minecraft:diorite", "minecraft:andesite",
            "minecraft:dirt", "minecraft:coarse_dirt", "minecraft:podzol", "minecraft:grass_block",
            "minecraft:mycelium", "minecraft:snow", "minecraft:packed_ice",
            "minecraft:terracotta", "minecraft:white_terracotta", "minecraft:orange_terracotta",
            "minecraft:magenta_terracotta", "minecraft:light_blue_terracotta",
            "minecraft:yellow_terracotta", "minecraft:lime_terracotta", "minecraft:pink_terracotta",
            "minecraft:gray_terracotta", "minecraft:light_gray_terracotta",
            "minecraft:cyan_terracotta", "minecraft:purple_terracotta", "minecraft:blue_terracotta",
            "minecraft:brown_terracotta", "minecraft:green_terracotta", "minecraft:red_terracotta",
            "minecraft:black_terracotta", "minecraft:sandstone", "minecraft:red_sandstone"};
        for (const char* n : names) {
            const std::uint16_t id = blockIdOf(n);
            if (id) s.insert(id);
        }
        return s;
    }();
    return ids;
}

// ChunkRandom.setStructureSeed(worldSeed, x, z)
void setStructureSeed(Random& r, std::int64_t worldSeed, int x, int z) {
    r.setSeed(worldSeed);
    const std::int64_t l = r.nextLong();
    const std::int64_t m = r.nextLong();
    r.setSeed((static_cast<std::int64_t>(x) * l) ^ (static_cast<std::int64_t>(z) * m) ^ worldSeed);
}

constexpr int CARVER_HEIGHT_LIMIT = 256;

// Cell access for the carving volume. `blocks` is the y-major volume
// produced by generateBlockVolume; carving only writes inside it.
struct CarveVolume {
    BlockVol& blocks;
    int originX, originZ, W, D, minY, H;
    std::uint16_t water, sand, gravel;

    bool inside(int wx, int wy, int wz) const {
        const int lx = wx - originX, lz = wz - originZ;
        return lx >= 0 && lx < W && lz >= 0 && lz < D && wy >= minY && wy < minY + H;
    }
    std::uint16_t get(int wx, int wy, int wz) const {
        if (!inside(wx, wy, wz)) return 0;
        return blocks[(static_cast<std::size_t>(wy - minY) * D + (wz - originZ)) * W + (wx - originX)];
    }
    void set(int wx, int wy, int wz, std::uint16_t id) {
        if (!inside(wx, wy, wz)) return;
        blocks[(static_cast<std::size_t>(wy - minY) * D + (wz - originZ)) * W + (wx - originX)] = id;
    }
};

// Carver.isPositionExcluded — flattens the bottom of each ellipsoid.
bool carvePositionExcluded(double fx, double fy, double fz) {
    return fy <= -0.7 || fx * fx + fy * fy + fz * fz >= 1.0;
}

struct CaveCarver {
    CarveVolume& vol;
    int tCX, tCZ;                 // target chunk coords (carveRegion clamps here)
    std::uint16_t lava;
    std::vector<std::uint64_t> mask; // 16*16*256 bits, chunk-local

    static constexpr int MASK_WORDS = (16 * 16 * 256 + 63) / 64;

    bool maskGet(int rx, int wy, int rz) const {
        const int i = rx | (rz << 4) | (wy << 8);
        return (mask[i >> 6] >> (i & 63)) & 1ULL;
    }
    void maskSet(int rx, int wy, int rz) {
        const int i = rx | (rz << 4) | (wy << 8);
        mask[i >> 6] |= 1ULL << (i & 63);
    }

    bool canCarveBlock(std::uint16_t state, std::uint16_t above) const {
        if (alwaysCarvableIds().count(state)) return true;
        return (state == vol.sand || state == vol.gravel) && above != vol.water;
    }

    // Carver.carveAtPoint
    void carveAtPoint(int wx, int wy, int wz, int rx, int rz, bool& touchedGrass) {
        if (maskGet(rx, wy, rz)) return;
        maskSet(rx, wy, rz);
        const std::uint16_t state = vol.get(wx, wy, wz);
        const std::uint16_t above = vol.get(wx, wy + 1, wz);
        const std::uint16_t below = vol.get(wx, wy - 1, wz);
        if (state == static_cast<std::uint16_t>(block::BlockId::GRASS_BLOCK) ||
            state == blockIdOf("minecraft:mycelium")) {
            touchedGrass = true;
        }
        if (!canCarveBlock(state, above)) return;
        if (wy < 11) {
            vol.set(wx, wy, wz, lava);
        } else {
            vol.set(wx, wy, wz, 0);
            if (touchedGrass && below == static_cast<std::uint16_t>(block::BlockId::DIRT)) {
                // Java replaces the exposed dirt with the biome's top material.
                vol.set(wx, wy - 1, wz,
                        state == blockIdOf("minecraft:mycelium")
                            ? blockIdOf("minecraft:mycelium")
                            : static_cast<std::uint16_t>(block::BlockId::GRASS_BLOCK));
            }
        }
    }

    // Carver.isRegionUncarvable — abort the whole ellipsoid if it contains water.
    bool regionHasWater(double cx, double cy, double cz, double xzSize, double ySize) const {
        int i = std::max(static_cast<int>(std::floor(cx - xzSize)) - tCX * 16 - 1, 0);
        int j = std::min(static_cast<int>(std::floor(cx + xzSize)) - tCX * 16 + 1, 16);
        int k = std::max(static_cast<int>(std::floor(cy - ySize)) - 1, 1);
        int l = std::min(static_cast<int>(std::floor(cy + ySize)) + 1, CARVER_HEIGHT_LIMIT - 8);
        int m = std::max(static_cast<int>(std::floor(cz - xzSize)) - tCZ * 16 - 1, 0);
        int n = std::min(static_cast<int>(std::floor(cz + xzSize)) - tCZ * 16 + 1, 16);
        for (int ox = i; ox < j; ++ox)
            for (int oz = m; oz < n; ++oz)
                for (int oy = k - 1; oy <= l + 1; ++oy)
                    if (vol.get(tCX * 16 + ox, oy, tCZ * 16 + oz) == vol.water) return true;
        return false;
    }

    // Carver.carveRegion
    void carveRegion(std::int64_t seed, double cx, double cy, double cz,
                     double xzSize, double ySize) {
        (void)seed; // Java derives a per-region Random from it; unused here.
        const int chunkBX = tCX * 16, chunkBZ = tCZ * 16;
        const double dcx = chunkBX + 8, dcz = chunkBZ + 8;
        if (cx < dcx - 16.0 - xzSize * 2.0 || cz < dcz - 16.0 - xzSize * 2.0 ||
            cx > dcx + 16.0 + xzSize * 2.0 || cz > dcz + 16.0 + xzSize * 2.0) return;
        int i = std::max(static_cast<int>(std::floor(cx - xzSize)) - chunkBX - 1, 0);
        int j = std::min(static_cast<int>(std::floor(cx + xzSize)) - chunkBX + 1, 16);
        int k = std::max(static_cast<int>(std::floor(cy - ySize)) - 1, 1);
        int l = std::min(static_cast<int>(std::floor(cy + ySize)) + 1, CARVER_HEIGHT_LIMIT - 8);
        int m = std::max(static_cast<int>(std::floor(cz - xzSize)) - chunkBZ - 1, 0);
        int n = std::min(static_cast<int>(std::floor(cz + xzSize)) - chunkBZ + 1, 16);
        if (i >= j || k >= l || m >= n) return;
        if (regionHasWater(cx, cy, cz, xzSize, ySize)) return;

        for (int o = i; o < j; ++o) {
            const int p = o + chunkBX;
            const double f = (p + 0.5 - cx) / xzSize;
            for (int q = m; q < n; ++q) {
                const int r = q + chunkBZ;
                const double g = (r + 0.5 - cz) / xzSize;
                if (f * f + g * g >= 1.0) continue;
                // Java's AtomicBoolean is per (o,q) column, shared down the y loop.
                bool touchedGrass = false;
                for (int s = l; s > k; --s) {
                    const double h = (s - 0.5 - cy) / ySize;
                    if (carvePositionExcluded(f, h, g)) continue;
                    carveAtPoint(p, s, r, o, q, touchedGrass);
                }
            }
        }
    }

    // Carver.canCarveBranch — stop tunnels that can no longer reach the target chunk.
    bool canCarveBranch(double x, double z, int branch, int branchCount, float baseWidth) const {
        const double d = tCX * 16 + 8;
        const double f = x - d;
        const double e = tCZ * 16 + 8;
        const double g = z - e;
        const double h = branchCount - branch;
        const double i = baseWidth + 2.0f + 16.0f;
        return f * f + g * g - h * h <= i * i;
    }

    // CaveCarver.carveTunnels
    void carveTunnels(std::int64_t seed, double x, double y, double z,
                      float baseWidth, float xzAngle, float yAngle,
                      int currentBranch, int height, double heightWidthRatio) {
        Random random(seed);
        const int i = random.nextInt(height / 2) + height / 4;
        const bool bl = random.nextInt(6) == 0;
        float f = 0.0f, g = 0.0f;
        for (int j = currentBranch; j < height; ++j) {
            const double d = 1.5 + std::sin(static_cast<float>(M_PI) * static_cast<float>(j) /
                                            static_cast<float>(height)) * baseWidth;
            const double e = d * heightWidthRatio;
            const float h = std::cos(yAngle);
            x += std::cos(xzAngle) * h;
            y += std::sin(yAngle);
            z += std::sin(xzAngle) * h;
            yAngle *= bl ? 0.92f : 0.7f;
            yAngle += g * 0.1f;
            xzAngle += f * 0.1f;
            g *= 0.9f;
            f *= 0.75f;
            g += (random.nextFloat() - random.nextFloat()) * random.nextFloat() * 2.0f;
            f += (random.nextFloat() - random.nextFloat()) * random.nextFloat() * 4.0f;
            if (j == i && baseWidth > 1.0f) {
                carveTunnels(random.nextLong(), x, y, z,
                             random.nextFloat() * 0.5f + 0.5f, xzAngle - static_cast<float>(M_PI) / 2.0f,
                             yAngle / 3.0f, j, height, 1.0);
                carveTunnels(random.nextLong(), x, y, z,
                             random.nextFloat() * 0.5f + 0.5f, xzAngle + static_cast<float>(M_PI) / 2.0f,
                             yAngle / 3.0f, j, height, 1.0);
                return;
            }
            if (random.nextInt(4) == 0) continue;
            if (!canCarveBranch(x, z, j, height, baseWidth)) return;
            carveRegion(seed, x, y, z, d, e);
        }
    }

    // CaveCarver.carveCave — the occasional large blob.
    void carveBlob(std::int64_t seed, double x, double y, double z,
                   float width, double heightWidthRatio) {
        const double d = 1.5 + std::sin(static_cast<float>(M_PI) / 2.0f) * width;
        const double e = d * heightWidthRatio;
        carveRegion(seed, x + 1.0, y, z, d, e);
    }

    // CaveCarver.carve — runs for one origin chunk (oCX,oCZ) carving into target (tCX,tCZ).
    void carveOriginChunk(int oCX, int oCZ, Random& rng) {
        constexpr int n = (4 * 2 - 1) * 16; // getBranchFactor()*2-1 * 16
        const int o = rng.nextInt(rng.nextInt(rng.nextInt(15) + 1) + 1);
        for (int p = 0; p < o; ++p) {
            const double sx = oCX * 16 + rng.nextInt(16);
            const double sy = rng.nextInt(rng.nextInt(120) + 8);
            const double sz = oCZ * 16 + rng.nextInt(16);
            int q = 1;
            if (rng.nextInt(4) == 0) {
                const float w = 1.0f + rng.nextFloat() * 6.0f;
                carveBlob(rng.nextLong(), sx, sy, sz, w, 0.5);
                q += rng.nextInt(4);
            }
            for (int r = 0; r < q; ++r) {
                const float ang = rng.nextFloat() * (static_cast<float>(M_PI) * 2.0f);
                const float yang = (rng.nextFloat() - 0.5f) / 4.0f;
                float wid = rng.nextFloat() * 2.0f + rng.nextFloat();
                if (rng.nextInt(10) == 0) wid *= rng.nextFloat() * rng.nextFloat() * 3.0f + 1.0f;
                const int len = n - rng.nextInt(n / 4);
                carveTunnels(rng.nextLong(), sx, sy, sz, wid, ang, yang, 0, len, 1.0);
            }
        }
    }
};

// ChunkGenerator.carve — for target chunk (tCX,tCZ), run carvers for every
// origin chunk in the 17x17 neighborhood. Land-biome cave probability is
// 0.14285715 (DefaultBiomeFeatures).
void carveTargetChunk(CarveVolume& vol, int tCX, int tCZ, std::int64_t worldSeed) {
    CaveCarver carver{vol, tCX, tCZ, lavaBlockId(), {}};
    carver.mask.assign(CaveCarver::MASK_WORDS, 0);
    Random rng;
    for (int ox = tCX - 8; ox <= tCX + 8; ++ox) {
        for (int oz = tCZ - 8; oz <= tCZ + 8; ++oz) {
            setStructureSeed(rng, worldSeed + 0 /* carver index: cave */, ox, oz);
            if (rng.nextFloat() > 0.14285715f) continue; // shouldCarve
            carver.carveOriginChunk(ox, oz, rng);
        }
    }
}

void recordPostCarveSurfaces(CarveVolume& vol, int cx, int cz, std::int64_t seed);

void carveCaves(BlockVol& blocks, int originX, int originZ, int W, int D,
                int minY, int H, std::int64_t worldSeed) {
    CarveVolume vol{blocks, originX, originZ, W, D, minY, H,
                    blockIdOf("minecraft:water"), blockIdOf("minecraft:sand"),
                    blockIdOf("minecraft:gravel")};
    // Carve each 16x16 chunk overlapping the volume, like Java's per-chunk pass.
    const int cx0 = originX / 16, cx1 = (originX + W - 1) / 16;
    const int cz0 = originZ / 16, cz1 = (originZ + D - 1) / 16;
    for (int cx = cx0; cx <= cx1; ++cx)
        for (int cz = cz0; cz <= cz1; ++cz) {
            carveTargetChunk(vol, cx, cz, worldSeed);
            recordPostCarveSurfaces(vol, cx, cz, worldSeed);
        }
}

struct TCfg { int min; int extra; enum class K{OAK,BIRCH,SPRUCE} k; };
TCfg treeCfg(const std::string& n) {
    if (n=="forest"||n=="wooded_hills"||n=="flower_forest") return {10,1,TCfg::K::OAK};
    if (n=="dark_forest"||n=="dark_forest_hills")           return {16,1,TCfg::K::OAK};
    if (n=="birch_forest"||n=="birch_forest_hills"||
        n=="tall_birch_forest"||n=="tall_birch_hills")      return {10,1,TCfg::K::BIRCH};
    if (n=="taiga"||n=="taiga_hills"||n=="taiga_mountains"||
        n=="snowy_taiga"||n=="snowy_taiga_hills"||n=="snowy_taiga_mountains"||
        n=="giant_tree_taiga"||n=="giant_tree_taiga_hills"||
        n=="giant_spruce_taiga"||n=="giant_spruce_taiga_hills") return {10,1,TCfg::K::SPRUCE};
    if (n=="jungle"||n=="jungle_hills"||n=="jungle_edge"||
        n=="modified_jungle"||n=="modified_jungle_edge"||
        n=="bamboo_jungle"||n=="bamboo_jungle_hills")       return {50,1,TCfg::K::OAK};
    if (n=="plains"||n=="sunflower_plains")                 return {0,10,TCfg::K::OAK};
    if (n=="savanna"||n=="savanna_plateau"||
        n=="shattered_savanna"||n=="shattered_savanna_plateau") return {1,5,TCfg::K::OAK};
    if (n=="swamp"||n=="swamp_hills")                       return {2,3,TCfg::K::OAK};
    if (n=="wooded_mountains"||n=="modified_gravelly_mountains") return {3,3,TCfg::K::SPRUCE};
    return {0,0,TCfg::K::OAK};
}

void placeTrees(BlockVol& blocks,
                OPN& tN, OPN& rN, OPN& cN, OPN& eN,
                const std::vector<int>& floorMap,
                int originX, int originZ, int W, int D, int minY, int H,
                std::int64_t seed) {

    // ---------------------------------------------------------------
    // Trees must be seeded per FIXED 16×16 chunk, not per snapshot.
    // If we seed from originX/W the seed changes every rechunk, which
    // moves trees around.  Instead we iterate over every 16×16 chunk
    // that overlaps this snapshot and seed each one from its immutable
    // world chunk coordinates (matches Java ChunkRandom.setSeed).
    // ---------------------------------------------------------------
    constexpr int CHUNK = 16;

    const int chunkX0 = originX / CHUNK;
    const int chunkZ0 = originZ / CHUNK;
    const int chunkX1 = (originX + W - 1) / CHUNK;
    const int chunkZ1 = (originZ + D - 1) / CHUNK;

    for (int cx = chunkX0; cx <= chunkX1; ++cx) {
        for (int cz = chunkZ0; cz <= chunkZ1; ++cz) {
            // World block origin of this chunk
            const int cwx = cx * CHUNK;
            const int cwz = cz * CHUNK;

            // Biome at chunk centre
            const gen::BiomeDefinition& cb =
                biomeAt(tN, rN, cN, eN, cwx + CHUNK/2, cwz + CHUNK/2);
            const TCfg cfg = treeCfg(cb.name);
            if (cfg.min == 0 && cfg.extra == 0) continue;

            // Fixed per-chunk seed — matches Java ChunkRandom.setSeed(worldSeed, x<<4, z<<4)
            // Using the same multipliers Java uses in ChunkRandom.setSeed(long, int, int):
            //   seed = worldSeed; l = nextLong()|1; m = nextLong()|1;
            //   n = chunkX*l + chunkZ*m ^ worldSeed; setSeed(n)
            // We approximate with the same constants from ChunkRandom.setSeed(x,z):
            //   l = x*341873128712 + z*132897987541
            Random rng(seed
                + static_cast<std::int64_t>(cx) * 341873128712LL
                + static_cast<std::int64_t>(cz) * 132897987541LL);

            int count = cfg.min + (cfg.extra > 0 && rng.nextInt(cfg.extra) == 0 ? 1 : 0);

            for (int t = 0; t < count; ++t) {
                // Random position within this chunk (2-block margin)
                const int wx = cwx + 2 + rng.nextInt(CHUNK - 4);
                const int wz = cwz + 2 + rng.nextInt(CHUNK - 4);

                // Convert to local snapshot coordinates
                const int lx = wx - originX;
                const int lz = wz - originZ;

                // Skip if outside snapshot bounds
                if (lx < 0 || lx >= W || lz < 0 || lz >= D) continue;

                const int surf = Heightmap::getSurface(floorMap, lx, lz, W);
                if (surf < SEA_LEVEL || surf + 10 >= minY + H) continue;

                const std::size_t aIdx = (static_cast<std::size_t>(surf+1-minY)*D+lz)*W+lx;
                if (blocks[aIdx] != 0) continue;

                const block::BlockId g = static_cast<block::BlockId>(
                    blocks[(static_cast<std::size_t>(surf-minY)*D+lz)*W+lx]);
                if (g != block::BlockId::GRASS_BLOCK && g != block::BlockId::DIRT &&
                    g != block::BlockId::PODZOL     && g != block::BlockId::COARSE_DIRT &&
                    g != block::BlockId::SNOW_BLOCK  && g != block::BlockId::MYCELIUM) continue;

                switch (cfg.k) {
                    case TCfg::K::OAK:    placeOak   (blocks,rng,lx,surf+1,lz,W,D,minY,H); break;
                    case TCfg::K::BIRCH:  placeBirch (blocks,rng,lx,surf+1,lz,W,D,minY,H); break;
                    case TCfg::K::SPRUCE: placeSpruce(blocks,rng,lx,surf+1,lz,W,D,minY,H); break;
                }
            }
        }
    }
}

} // anonymous namespace

// ============================================================
// Public API
// ============================================================

std::vector<std::uint8_t> ChunkSerializer::generateBiomeMap(
        std::int64_t seed, int originX, int originZ, int W, int D) {
    Random rng(seed);
    OPN tN(rng, 2); OPN rN(rng, 2);
    OPN cN(rng, 2); OPN eN(rng, 2);
    std::vector<std::uint8_t> bm(static_cast<std::size_t>(W)*D, 1);
    for (int z=0;z<D;++z)
        for (int x=0;x<W;++x)
            bm[static_cast<std::size_t>(z)*W+x]=
                biomeAt(tN,rN,cN,eN,originX+x,originZ+z).id;
    return bm;
}

std::vector<std::uint16_t> ChunkSerializer::generateBlockVolume(
        std::int64_t seed,
        int originX, int originZ,
        int W, int D, int minY, int H) {

    // ============================================================
    // Seed the samplers exactly as Java does.
    //
    // Java: ChunkRandom(this.seed) → consume 2620 → noiseSampler(16)
    //       field_16574(16) → field_16581(16) → field_16575(8) → surfaceDepthNoise(4)
    // We replicate this sequence using our Java-LCG-compatible Random.
    //
    // But: we need separate biome-lookup samplers. We seed those from
    // seed+{0..3} to keep them consistent and separate.
    // ============================================================
    TerrainSamplers ts(seed);
    OPN& tN = ts.tN; OPN& rN = ts.rN;
    OPN& cN = ts.cN; OPN& eN = ts.eN;
    OPN& depthSampler = ts.depthSampler;
    OPN& noiseA = ts.noiseA; OPN& noiseB = ts.noiseB;
    OPN& noiseC = ts.noiseC; OPN& surfDepth = ts.surfDepth;

    // ---- Build noise columns ----
    // For a volume of width W × depth D, we need noise columns at
    // every HRES-block interval: (W/HRES+1) × (D/HRES+1) columns.
    const int nCX = W / HRES + 1;
    const int nCZ = D / HRES + 1;
    const int colLen = NSY + 1;   // 33

    // noiseGrid[cx][cz][cy] indexed as (cx*nCZ + cz)*colLen + cy
    std::vector<double> noiseGrid(static_cast<std::size_t>(nCX) * nCZ * colLen);
    auto NI = [&](int cx, int cz, int cy) -> std::size_t {
        return (static_cast<std::size_t>(cx) * nCZ + cz) * colLen + cy;
    };

    for (int cx = 0; cx < nCX; ++cx) {
        for (int cz = 0; cz < nCZ; ++cz) {
            // noise-column coordinates in Java = (chunkX * noiseSizeX + cx),
            // but here originX/HRES gives the chunk offset
            const int ncx = originX / HRES + cx;
            const int ncz = originZ / HRES + cz;
            std::vector<double> col(colLen);
            sampleNoiseColumn(col, ncx, ncz,
                              noiseA, noiseB, noiseC,
                              tN, rN, cN, eN, depthSampler);
            for (int cy = 0; cy < colLen; ++cy)
                noiseGrid[NI(cx, cz, cy)] = col[cy];
        }
    }

    // ---- Trilinear interpolation → populate blocks ----
    // Java populateNoise: iterates noiseSizeX × noiseSizeZ × noiseSizeY cells,
    // each cell is HRES×HRES×VRES blocks.
    std::vector<std::uint16_t> blocks(static_cast<std::size_t>(W)*D*H, 0u);

    for (int cx = 0; cx < nCX - 1; ++cx) {
        for (int cz = 0; cz < nCZ - 1; ++cz) {
            for (int cy = 0; cy < NSY; ++cy) {
                // 8 corners of this noise cell
                const double d000 = noiseGrid[NI(cx,   cz,   cy  )];
                const double d100 = noiseGrid[NI(cx+1, cz,   cy  )];
                const double d010 = noiseGrid[NI(cx,   cz+1, cy  )];
                const double d110 = noiseGrid[NI(cx+1, cz+1, cy  )];
                const double d001 = noiseGrid[NI(cx,   cz,   cy+1)];
                const double d101 = noiseGrid[NI(cx+1, cz,   cy+1)];
                const double d011 = noiseGrid[NI(cx,   cz+1, cy+1)];
                const double d111 = noiseGrid[NI(cx+1, cz+1, cy+1)];

                for (int dy = VRES - 1; dy >= 0; --dy) {
                    const int by = minY + cy * VRES + dy;
                    if (by < minY || by >= minY + H) continue;
                    const double ty = static_cast<double>(dy) / VRES;

                    for (int dx = 0; dx < HRES; ++dx) {
                        const int bx = cx * HRES + dx;
                        if (bx >= W) break;
                        const double tx = static_cast<double>(dx) / HRES;

                        for (int dz = 0; dz < HRES; ++dz) {
                            const int bz = cz * HRES + dz;
                            if (bz >= D) break;
                            const double tz = static_cast<double>(dz) / HRES;

                            // Trilinear
                            double aq =
                                d000*(1-tx)*(1-ty)*(1-tz) +
                                d100*  tx  *(1-ty)*(1-tz) +
                                d010*(1-tx)*(1-ty)*  tz   +
                                d110*  tx  *(1-ty)*  tz   +
                                d001*(1-tx)*  ty  *(1-tz) +
                                d101*  tx  *  ty  *(1-tz) +
                                d011*(1-tx)*  ty  *  tz   +
                                d111*  tx  *  ty  *  tz;

                            // Java: clamp to [-1,1], smooth: ar = ar/2 - ar^3/24
                            double ar = clamp(aq / 200.0, -1.0, 1.0);
                            ar = ar / 2.0 - ar * ar * ar / 24.0;

                            const std::size_t idx =
                                (static_cast<std::size_t>(by-minY)*D + bz)*W + bx;
                            if (ar > 0.0)
                                blocks[idx] = static_cast<std::uint16_t>(block::BlockId::STONE);
                            else if (by < SEA_LEVEL)
                                blocks[idx] = static_cast<std::uint16_t>(block::BlockId::WATER);
                        }
                    }
                }
            }
        }
    }

    // ---- Cave carving (before heightmaps so carved terrain is measured) ----
    carveCaves(blocks, originX, originZ, W, D, minY, H, seed);

    // ---- Heightmaps ----
    const std::vector<int> worldSurface =
        Heightmap::build(blocks, W, D, H, minY, Heightmap::Type::WORLD_SURFACE_WG);
    const std::vector<int> oceanFloor =
        Heightmap::build(blocks, W, D, H, minY, Heightmap::Type::OCEAN_FLOOR_WG);

    // ---- buildSurface  (biome surface layering) ----
    // surfaceDepthNoise sampled at scale 0.0625 like Java
    for (int bz = 0; bz < D; ++bz) {
        for (int bx = 0; bx < W; ++bx) {
            const int wx = originX + bx;
            const int wz = originZ + bz;
            const gen::BiomeDefinition& biome = biomeAt(tN,rN,cN,eN, wx, wz);
            const int surfY = Heightmap::getSurface(worldSurface, bx, bz, W);
            if (surfY < minY) continue;

            // surfaceDepthNoise for this column (4-octave at 0.0625 scale)
            const double depthNoise = surfDepth.sample(wx * 0.0625, wz * 0.0625, 0.0625,
                                                        0.0625 * bx);
            // Typical surface builder: fill = (int)(depthNoise/3 + 3 + rand*0.25)
            // We use a fixed 4 layers (simplified) — matches Java's 1 surface + 3 dirt
            const int fillDepth = static_cast<int>(depthNoise / 3.0 + 3.0);
            const int clampedFill = std::max(1, std::min(fillDepth, 5));

            int layers = 0;
            bool entered = false;
            for (int by = surfY; by >= minY && layers <= clampedFill; --by) {
                const std::size_t idx = (static_cast<std::size_t>(by-minY)*D+bz)*W+bx;
                const std::uint16_t cur = blocks[idx];
                if (cur == 0) { entered = false; layers = 0; continue; }
                if (static_cast<block::BlockId>(cur) != block::BlockId::STONE) break;
                if (!entered) { entered = true; layers = 0; }
                if (layers == 0)
                    blocks[idx] = static_cast<std::uint16_t>(
                        by < SEA_LEVEL ? biome.underwaterBlock : biome.surfaceBlock);
                else
                    blocks[idx] = static_cast<std::uint16_t>(biome.subsurfaceBlock);
                ++layers;
            }
            // Bedrock at y=0 (minY)
            blocks[static_cast<std::size_t>(0*D+bz)*W+bx] =
                static_cast<std::uint16_t>(block::BlockId::BEDROCK);
        }
    }

    // ---- Structure starts and pieces ----
    structure::StructureContext structureContext{
        blocks, worldSurface, oceanFloor, originX, originZ, W, D, minY, H, seed,
        [&](int worldX, int worldZ) -> const gen::BiomeDefinition& {
            return biomeAt(tN, rN, cN, eN, worldX, worldZ);
        }
    };
    structure::StructureManager::generateStructures(structureContext);

    // ---- Tree pass ----
    loadTreeIds();
    if (gT.loaded)
        placeTrees(blocks, tN,rN,cN,eN, oceanFloor,
                   originX, originZ, W, D, minY, H, seed);

    return blocks;
}

// ============================================================
// terrainSurfaceY
//
// Returns the world Y of the topmost solid (density > 0) terrain
// block at column (wx, wz), or -1 if the column is all air.
// This is a pure function of (seed, wx, wz) — independent of which
// chunk snapshot is being generated — so structures anchored to it
// stay vertically consistent across chunk boundaries.
// ============================================================
namespace {

// Topmost terrain Y at a world column — the pre-carve theoretical surface.
// This is a pure function of (seed, wx, wz) — independent of which
// chunk snapshot is being generated — so structure anchors sample the
// same value from every overlapping chunk.
int surfaceYImpl(std::int64_t seed, int wx, int wz) {
    auto floorDiv = [](int v, int d) {
        int q = v / d;
        if (v % d < 0) --q;
        return q;
    };

    TerrainSamplers ts(seed);
    const int cx = floorDiv(wx, HRES);
    const int cz = floorDiv(wz, HRES);

    // Noise columns at the four corners of the containing cell.
    std::vector<double> c00(NSY + 1), c10(NSY + 1), c01(NSY + 1), c11(NSY + 1);
    sampleNoiseColumn(c00, cx,   cz,   ts.noiseA, ts.noiseB, ts.noiseC,
                      ts.tN, ts.rN, ts.cN, ts.eN, ts.depthSampler);
    sampleNoiseColumn(c10, cx+1, cz,   ts.noiseA, ts.noiseB, ts.noiseC,
                      ts.tN, ts.rN, ts.cN, ts.eN, ts.depthSampler);
    sampleNoiseColumn(c01, cx,   cz+1, ts.noiseA, ts.noiseB, ts.noiseC,
                      ts.tN, ts.rN, ts.cN, ts.eN, ts.depthSampler);
    sampleNoiseColumn(c11, cx+1, cz+1, ts.noiseA, ts.noiseB, ts.noiseC,
                      ts.tN, ts.rN, ts.cN, ts.eN, ts.depthSampler);

    const double tx = static_cast<double>(wx - cx * HRES) / HRES;
    const double tz = static_cast<double>(wz - cz * HRES) / HRES;

    for (int wy = 255; wy >= 0; --wy) {
        const int cy = wy / VRES;
        const double ty = static_cast<double>(wy - cy * VRES) / VRES;
        const double d000 = c00[cy],     d100 = c10[cy];
        const double d010 = c01[cy],     d110 = c11[cy];
        const double d001 = c00[cy + 1], d101 = c10[cy + 1];
        const double d011 = c01[cy + 1], d111 = c11[cy + 1];
        const double aq =
            d000*(1-tx)*(1-ty)*(1-tz) + d100*  tx  *(1-ty)*(1-tz) +
            d010*(1-tx)*(1-ty)*  tz   + d110*  tx  *(1-ty)*  tz   +
            d001*(1-tx)*  ty  *(1-tz) + d101*  tx  *  ty  *(1-tz) +
            d011*(1-tx)*  ty  *  tz   + d111*  tx  *  ty  *  tz;
        double ar = clamp(aq / 200.0, -1.0, 1.0);
        ar = ar / 2.0 - ar * ar * ar / 24.0;
        if (ar <= 0.0) continue;
        return wy;
    }
    return -1;
}

int cachedSurfaceY(std::int64_t seed, int wx, int wz) {
    // Results are cached per thread; structure anchors are queried once
    // per candidate chunk and reused by every overlapping chunk.
    static thread_local std::unordered_map<std::uint64_t, int> cache;
    const std::uint64_t key =
        static_cast<std::uint64_t>(seed) * 0x9E3779B97F4A7C15ULL
        ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(wx)) << 32)
        ^ static_cast<std::uint64_t>(static_cast<std::uint32_t>(wz));
    if (auto it = cache.find(key); it != cache.end()) return it->second;
    if (cache.size() > 16384) cache.clear();
    const int result = surfaceYImpl(seed, wx, wz);
    cache.emplace(key, result);
    return result;
}

// Post-carve column surfaces recorded while carving each chunk.
// nonAir: topmost non-air block (Java WORLD_SURFACE_WG heightmap —
// includes water/lava). solid: topmost non-fluid block (seabed/ground).
struct PostCarveSurfaces {
    std::array<std::int16_t, 256> nonAir;
    std::array<std::int16_t, 256> solid;
};

std::unordered_map<std::uint64_t, PostCarveSurfaces>& postCarveSurfaceCache() {
    static thread_local std::unordered_map<std::uint64_t, PostCarveSurfaces> cache;
    return cache;
}

std::uint64_t chunkSurfaceKey(std::int64_t seed, int cx, int cz) {
    return static_cast<std::uint64_t>(seed) * 0x9E3779B97F4A7C15ULL
        ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(cx)) << 40)
        ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(cz)) << 16);
}

// Called by carveCaves after a chunk is carved: scans the volume and
// records the topmost surviving block of every column in the chunk.
void recordPostCarveSurfaces(CarveVolume& vol, int cx, int cz, std::int64_t seed) {
    auto& cache = postCarveSurfaceCache();
    if (cache.size() > 8192) cache.clear();
    PostCarveSurfaces s;
    s.nonAir.fill(-1);
    s.solid.fill(-1);
    for (int rz = 0; rz < 16; ++rz) {
        for (int rx = 0; rx < 16; ++rx) {
            const int wx = cx * 16 + rx, wz = cz * 16 + rz;
            for (int wy = vol.minY + vol.H - 1; wy >= vol.minY; --wy) {
                if (!vol.inside(wx, wy, wz)) continue;
                const std::uint16_t id = vol.get(wx, wy, wz);
                if (id == 0) continue;
                const std::size_t ci = static_cast<std::size_t>(rz) * 16 + rx;
                if (s.nonAir[ci] < 0) s.nonAir[ci] = static_cast<std::int16_t>(wy);
                if (id != vol.water && id != lavaBlockId() && s.solid[ci] < 0)
                    s.solid[ci] = static_cast<std::int16_t>(wy);
                if (s.nonAir[ci] >= 0 && s.solid[ci] >= 0) break;
            }
        }
    }
    cache[chunkSurfaceKey(seed, cx, cz)] = s;
}

int postCarveSurfaceY(std::int64_t seed, int wx, int wz, bool solid) {
    auto floorDiv = [](int v, int d) {
        int q = v / d;
        if (v % d < 0) --q;
        return q;
    };
    const int cx = floorDiv(wx, 16), cz = floorDiv(wz, 16);
    const auto it = postCarveSurfaceCache().find(chunkSurfaceKey(seed, cx, cz));
    if (it == postCarveSurfaceCache().end()) {
        // Chunk not carved in this session — fall back to the theoretical surface.
        return cachedSurfaceY(seed, wx, wz);
    }
    const std::size_t ci = static_cast<std::size_t>(wz - cz * 16) * 16 + (wx - cx * 16);
    const std::int16_t y = solid ? it->second.solid[ci] : it->second.nonAir[ci];
    return y < 0 ? cachedSurfaceY(seed, wx, wz) : static_cast<int>(y);
}

} // namespace

int ChunkSerializer::terrainSurfaceY(std::int64_t seed, int wx, int wz) {
    return cachedSurfaceY(seed, wx, wz);
}

int ChunkSerializer::surfaceYAfterCaves(std::int64_t seed, int wx, int wz) {
    return postCarveSurfaceY(seed, wx, wz, false);
}

int ChunkSerializer::surfaceYAfterCavesSolid(std::int64_t seed, int wx, int wz) {
    return postCarveSurfaceY(seed, wx, wz, true);
}

} // namespace world
