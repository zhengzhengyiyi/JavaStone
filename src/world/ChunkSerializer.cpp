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
        h  += noiseA.getOctave(l)->sample(m, n, o, p, y * p) / k;
        iv += noiseB.getOctave(l)->sample(m, n, o, p, y * p) / k;
        if (l < 8) {
            j += selector.getOctave(l)->sample(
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
    Random biomeRng(seed);
    OPN tN(biomeRng, 2);
    OPN rN(biomeRng, 2);
    OPN cN(biomeRng, 2);
    OPN eN(biomeRng, 2);

    // Main terrain random — matches Java's ChunkRandom(seed)
    Random terrainRng(seed);
    // consume(2620): advance by 2620 next(1) calls
    for (int i = 0; i < 2620; ++i) terrainRng.next(1);

    // Depth sampler (the noiseSampler field in OverworldChunkGenerator)
    OPN depthSampler(terrainRng, 16);

    // field_16574, field_16581, field_16575, surfaceDepthNoise
    // (order matches SurfaceChunkGenerator constructor)
    OPN noiseA(terrainRng, 16);   // field_16574
    OPN noiseB(terrainRng, 16);   // field_16581
    OPN noiseC(terrainRng, 8);    // field_16575 (selector)
    // surfaceDepthNoise uses 4 octaves (simplex in Java, but we use Perlin)
    OPN surfDepth(terrainRng, 4);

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

} // namespace world
