#include "world/ChunkSerializer.h"

#include "block/Blocks.h"
#include "util/Random.h"
#include "util/noise/NoiseSampler.h"
#include "world/gen/BiomeLayers.h"
#include "world/gen/feature/FeatureWorld.h"
#include "world/gen/feature/VanillaFeatures.h"
#include "world/Heightmap.h"
#include "world/WorldGenSettings.h"
#include "world/gen/BiomeRegistry.h"
#include "world/gen/NetherBiomeRegistry.h"
#include "world/structure/StructureManager.h"
#include "world/structure/NetherFortressGenerator.h"
#include "world/structure/BastionRemnantGenerator.h"
#include "world/structure/NetherFossilGenerator.h"
#include "world/structure/RuinedPortalGenerator.h"
#include "world/structure/TemplateFeature.h"
#include "world/structure/StructureTemplate.h"
#include "world/ChestLoot.h"
#include "world/StructureEntitySpawns.h"
#include "util/Logger.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <vector>

static bool g_profileChunks = std::getenv("JAVASTONE_PROFILE_CHUNKS") != nullptr;
static long long g_profNoiseRangeUs = 0;
static long long g_profNoise3DUs = 0;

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
// Java seeding sequence (SurfaceChunkGenerator + OverworldChunkGenerator
// constructors share one ChunkRandom(worldSeed)):
//   Random(seed) → noiseA(16) → noiseB(16) → noiseC(8) → surfDepth(4, simplex)
//   → consume(2620) → depthSampler(16)
// Shared with terrainSurfaceY so structure anchors sample the same
// deterministic terrain field regardless of which chunk generates.
// ============================================================
struct TerrainSamplers {
    // Java SurfaceChunkGenerator ctor seeds, in order, from
    // ChunkRandom(worldSeed): field_16574(16), field_16581(16),
    // field_16575(8), surfaceDepthNoise = OctaveSimplexNoiseSampler(4)
    // (useSimplexNoise=true for the Overworld).
    // OverworldChunkGenerator ctor then does random.consume(2620) and
    // creates noiseSampler = OctavePerlinNoiseSampler(16) LAST — that is
    // depthSampler, used only by computeNoiseRange's sampleNoise.
    Random terrainRng;
    OPN noiseA, noiseB, noiseC;
    util::noise::OctaveSimplexNoiseSampler surfDepth;
    OPN depthSampler;

    explicit TerrainSamplers(std::int64_t seed)
        : terrainRng(seed),
          noiseA(terrainRng, 16), noiseB(terrainRng, 16),
          noiseC(terrainRng, 8), surfDepth(terrainRng, 4),
          depthSampler(makeDepthSampler(terrainRng)) {}

    static OPN makeDepthSampler(Random& r) {
        for (int i = 0; i < 2620; ++i) r.next(1);   // Java random.consume(2620)
        return OPN(r, 16);
    }
};

const gen::BiomeDefinition& biomeAtNoiseGen(std::int64_t seed, int x, int z);

// ============================================================
// Java 1.16 SurfaceChunkGenerator + ChunkGeneratorType.Preset
// noise configs (ChunkGeneratorType.Preset.createCavesType /
// createIslandsType / createOverworldType). The single-biome
// buffet generators run this NoiseConfig-driven pipeline; only
// the parameters differ. Values are exact ports of the Java
// preset tables.
// ============================================================
struct SurfacePreset {
    int height;                 // NoiseConfig.height (gen ceiling)
    int sizeH, sizeV;           // NoiseConfig sizes → res = size*4
    double xzScale, yScale;     // NoiseSamplingConfig scales
    double xzFactor, yFactor;   // NoiseSamplingConfig factors
    int topTarget, topSize; double topOffset;    // SlideConfig(target,size,offset)
    int botTarget, botSize; double botOffset;
    double densityFactor, densityOffset;
    bool simplexSurface, randomDensityOffset;
    int bedrockCeilingY, bedrockFloorY;
    int seaLevel;
};

// Preset.OVERWORLD (used by single_biome_surface)
const SurfacePreset kPresetSurface = {
    256, 1, 2,
    0.9999999814507745, 0.9999999814507745, 80.0, 160.0,
    -10, 3, 0.0,  -30, 0, 0.0,
    1.0, -0.46875,
    true, true,
    -10, 0, 63
};
// Preset.CAVES (single_biome_caves)
const SurfacePreset kPresetCaves = {
    128, 1, 2,
    1.0, 3.0, 80.0, 60.0,
    120, 3, 0.0,  320, 4, -1.0,
    0.0, 0.019921875,
    false, false,
    0, 0, 32
};
// Preset.FLOATING_ISLANDS (single_biome_floating_islands)
const SurfacePreset kPresetIslands = {
    128, 2, 1,
    2.0, 1.0, 80.0, 160.0,
    -3000, 64, -46.0,  -30, 7, 1.0,
    0.0, 0.0,
    true, false,
    -10, -10, 0
};

const SurfacePreset* surfacePresetForType(WorldGeneratorType type) {
    switch (type) {
        case WorldGeneratorType::SingleBiomeSurface:        return &kPresetSurface;
        case WorldGeneratorType::SingleBiomeCaves:           return &kPresetCaves;
        case WorldGeneratorType::SingleBiomeFloatingIslands: return &kPresetIslands;
        default: return nullptr;
    }
}

struct ResolvedSurfacePreset {
    const SurfacePreset* p;
    int horizRes, vertRes;      // horizontalNoiseResolution / verticalNoiseResolution
    int noiseSizeX, noiseSizeY, noiseSizeZ;
};

ResolvedSurfacePreset resolveSurfacePreset(const SurfacePreset& p) {
    const int hr = p.sizeH * 4, vr = p.sizeV * 4;
    return {&p, hr, vr, 16 / hr, p.height / vr, 16 / hr};
}

// SurfaceChunkGenerator noise fields, seeded exactly like the Java
// constructor: ChunkRandom(seed) → lower(16) → upper(16) →
// interpolation(8) → surfaceDepthNoise(simplex or perlin, 4) →
// consume(2620) → field_24776(16, random-density-offset sampler).
struct SurfaceNoiseSamplers {
    Random rng;
    OPN lower, upper, interp;
    std::unique_ptr<util::noise::OctaveSimplexNoiseSampler> surfDepthX;
    std::unique_ptr<OPN> surfDepthP;
    std::unique_ptr<OPN> densityField;

    explicit SurfaceNoiseSamplers(std::int64_t seed, bool simplexSurface)
        : rng(seed), lower(rng, 16), upper(rng, 16), interp(rng, 8) {
        if (simplexSurface)
            surfDepthX = std::make_unique<util::noise::OctaveSimplexNoiseSampler>(rng, 4);
        else
            surfDepthP = std::make_unique<OPN>(rng, 4);
        for (int i = 0; i < 2620; ++i) rng.next(1);   // random.consume(2620)
        densityField = std::make_unique<OPN>(rng, 16);
    }

    // Java NoiseSampler.sample(x, y, z, w) 4-arg used by buildSurface.
    double surfDepth(double x, double y, double z, double w) const {
        if (surfDepthX) return surfDepthX->sample(x, y, z, w);
        return surfDepthP->sample(x, y, z, 0.0, w, false);
    }
};

// SurfaceChunkGenerator.sampleNoise — 16-octave lerp of the three
// interpolated noise fields with preset sampling scales.
static double presetSampleNoise(OPN& lower, OPN& upper, OPN& interp,
                                int x, int y, int z,
                                double hScale, double vScale,
                                double hStretch, double vStretch) {
    double d = 0.0, e = 0.0, f = 0.0, g = 1.0;
    for (int i = 0; i < 16; ++i) {
        const double h = OPN::maintainPrecision(x * hScale * g);
        const double j = OPN::maintainPrecision(y * vScale * g);
        const double k = OPN::maintainPrecision(z * hScale * g);
        const double l = vScale * g;
        if (auto* o = lower.getOctave(i))   d += o->sample(h, j, k, l, y * l) / g;
        if (auto* o = upper.getOctave(i))   e += o->sample(h, j, k, l, y * l) / g;
        if (i < 8) {
            if (auto* o = interp.getOctave(i)) f += o->sample(
                OPN::maintainPrecision(x * hStretch * g),
                OPN::maintainPrecision(y * vStretch * g),
                OPN::maintainPrecision(z * hStretch * g),
                vStretch * g, y * vStretch * g) / g;
        }
        g /= 2.0;
    }
    return clampedLerp(d / 512.0, e / 512.0, (f / 10.0 + 1.0) / 2.0);
}

// SurfaceChunkGenerator.method_28553 — random density offset used by
// presets with randomDensityOffset (the single-biome surface preset).
static double presetDensityOffset(OPN& density, int x, int z) {
    const double d = density.sample(x * 200.0, 10.0, z * 200.0, 1.0, 0.0, true);
    const double e = d < 0.0 ? -d * 0.3 : d;
    const double f = e * 24.575625 - 2.0;
    if (f < 0.0) return f * 0.009486607142857142;
    return std::min(f, 1.0) * 0.006640625;
}

// SurfaceChunkGenerator.sampleNoiseColumn — fills buf[0..noiseSizeY]
// with pre-interpolation density values for one noise column.
static void presetSampleNoiseColumn(double* buf, int x, int z,
                                    const ResolvedSurfacePreset& R,
                                    SurfaceNoiseSamplers& ts,
                                    std::int64_t seed) {
    const SurfacePreset& P = *R.p;
    // Biome depth/scale weights (sampleNoiseColumn's 5x5 gather).
    float f = 0.0f, g = 0.0f, h = 0.0f;
    const float centerDepth = biomeAtNoiseGen(seed, x, z).baseHeight;
    for (int l = -2; l <= 2; ++l) {
        for (int m = -2; m <= 2; ++m) {
            const gen::BiomeDefinition& b = biomeAtNoiseGen(seed, x + l, z + m);
            const float n = b.baseHeight;      // Biome.getDepth()
            const float o = b.heightVariation; // Biome.getScale()
            const float p = n, q = o;          // amplified=false for our presets
            const float r = n > centerDepth ? 0.5f : 1.0f;
            const float s = r * BIOME_WEIGHTS[(l + 2) + (m + 2) * 5] / (p + 2.0f);
            f += q * s;
            g += p * s;
            h += s;
        }
    }
    const float t = g / h;
    const float u = f / h;
    const double d = static_cast<double>(t * 0.5f - 0.125f) * 0.265625;
    const double e = 96.0 / (static_cast<double>(u) * 0.9 + 0.1);

    const double ah = P.randomDensityOffset ? presetDensityOffset(*ts.densityField, x, z) : 0.0;
    const double yScale  = 684.412 * P.xzScale;
    const double vScale  = 684.412 * P.yScale;
    const double hStretch = yScale / P.xzFactor;
    const double vStretch = vScale / P.yFactor;

    for (int ak = 0; ak <= R.noiseSizeY; ++ak) {
        double al = presetSampleNoise(ts.lower, ts.upper, ts.interp,
                                      x, ak, z, yScale, vScale, hStretch, vStretch);
        const double am = 1.0 - static_cast<double>(ak) * 2.0 / R.noiseSizeY + ah;
        const double an = am * P.densityFactor + P.densityOffset;
        const double ao = (an + d) * e;
        al = ao > 0.0 ? al + ao * 4.0 : al + ao;
        if (P.topSize > 0) {
            const double ap = (static_cast<double>(R.noiseSizeY - ak) - P.topOffset) / P.topSize;
            al = clampedLerp(static_cast<double>(P.topTarget), al, ap);
        }
        if (P.botSize > 0) {
            const double ap = (static_cast<double>(ak) - P.botOffset) / P.botSize;
            al = clampedLerp(static_cast<double>(P.botTarget), al, ap);
        }
        buf[ak] = al;
    }
}

// Density → block state (SurfaceChunkGenerator.getBlockState):
// density > 0 → defaultBlock (stone); y < seaLevel → defaultFluid
// (water); else air. Returns 0 for air.
inline std::uint16_t presetBlockForDensity(double density, int worldY,
                                           const SurfacePreset& P) {
    if (density > 0.0)
        return static_cast<std::uint16_t>(block::BlockId::STONE);
    if (worldY < P.seaLevel)
        return static_cast<std::uint16_t>(block::BlockId::WATER);
    return 0;
}

// Trilinear-smoothed density at a noise cell corner set — the same
// clamp+smooth SurfaceChunkGenerator.populateNoise applies per block.
// c?? point at the column's cellY / cellY+1 samples.
inline double presetDensityAt(const double* c00, const double* c10,
                              const double* c01, const double* c11,
                              double tx, double ty, double tz, int cellY) {
    const double d000 = c00[cellY],     d100 = c10[cellY];
    const double d010 = c01[cellY],     d110 = c11[cellY];
    const double d001 = c00[cellY + 1], d101 = c10[cellY + 1];
    const double d011 = c01[cellY + 1], d111 = c11[cellY + 1];
    const double aq =
        d000 * (1 - tx) * (1 - ty) * (1 - tz) + d100 *  tx  * (1 - ty) * (1 - tz) +
        d010 * (1 - tx) * (1 - ty) *  tz   + d110 *  tx  * (1 - ty) *  tz   +
        d001 * (1 - tx) *  ty  * (1 - tz) + d101 *  tx  *  ty  * (1 - tz) +
        d011 * (1 - tx) *  ty  *  tz   + d111 *  tx  *  ty  *  tz;
    double an = clamp(aq / 200.0, -1.0, 1.0);
    return an / 2.0 - an * an * an / 24.0;
}

// Java SurfaceChunkGenerator.buildBedrock — randomized 5-layer windows
// at the floor and ceiling Y from the preset's bedrock config. Runs
// per 16x16 chunk like Java: ChunkRandom.setTerrainSeed(cx, cz) seeds
// one Random consumed column-by-column in BlockPos.iterate order
// (x fastest, z outermost).
void presetBuildBedrock(std::vector<std::uint16_t>& blocks, int originX, int originZ,
                        int W, int D, int minY, int H,
                        const SurfacePreset& P) {
    const int k = P.bedrockFloorY;
    const int l = P.height - 1 - P.bedrockCeilingY;
    const bool blCeil = l + 4 >= 0 && l < P.height;
    const bool blFloor = k + 4 >= 0 && k < P.height;
    if (!blCeil && !blFloor) return;
    const std::uint16_t bedrock =
        static_cast<std::uint16_t>(block::BlockId::BEDROCK);
    auto floorDiv = [](int v) { return v >= 0 ? v / 16 : (v - 15) / 16; };
    const int cx0 = floorDiv(originX), cx1 = floorDiv(originX + W - 1);
    const int cz0 = floorDiv(originZ), cz1 = floorDiv(originZ + D - 1);
    for (int cz = cz0; cz <= cz1; ++cz) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            const std::int64_t chunkSeed = static_cast<std::int64_t>(
                static_cast<std::uint64_t>(static_cast<std::uint64_t>(
                    static_cast<std::uint32_t>(cx)) * 341873128712ULL) +
                static_cast<std::uint64_t>(static_cast<std::uint32_t>(cz)) *
                    132897987541ULL);
            Random rng(chunkSeed);
            for (int lz = 0; lz < 16; ++lz) {          // z outermost (Java iterate)
                for (int lx = 0; lx < 16; ++lx) {      // x fastest
                    const int wx = cx * 16 + lx, wz = cz * 16 + lz;
                    const int vx = wx - originX, vz = wz - originZ;
                    if (vx < 0 || vx >= W || vz < 0 || vz >= D) continue;
                    auto set = [&](int wy) {
                        if (wy < minY || wy >= minY + H) return;
                        blocks[(static_cast<std::size_t>(wy - minY) * D + vz) * W + vx] =
                            bedrock;
                    };
                    if (blCeil) {
                        for (int n = 0; n < 5; ++n) {
                            if (n > rng.nextInt(5)) continue;
                            set(l - n);
                        }
                    }
                    if (blFloor) {
                        for (int n = 4; n >= 0; --n) {
                            if (n > rng.nextInt(5)) continue;
                            set(k + n);
                        }
                    }
                }
            }
        }
    }
}

// ============================================================
// Biome lookup — Java 1.14.4 VanillaLayeredBiomeSource.
// Two samplers like Java's BiomeLayerSampler[0]/[1]:
//   noiseGen — getBiomeForNoiseGen, sampled at noise-column coords
//              (feeds OverworldChunkGenerator.computeNoiseRange depths)
//   cell     — getBiome (CellScaleLayer), sampled at block coords
//              (feeds surface, decorations, trees, biome array)
// Values are Java Registry.BIOME raw ids; unknown ids fall back to
// Biomes.DEFAULT (= ocean, id 0) like BiomeLayerSampler.getBiome.
// ============================================================
// Java Registry.BIOME.get(id): exact raw-id match; unknown ids fall back
// to Biomes.DEFAULT (= ocean, id 0) — no low-byte truncation.
const gen::BiomeDefinition& biomeDefForId(int id) {
    for (const auto& b : gen::BiomeRegistry::all())
        if (b.id == id) return b;
    return gen::BiomeRegistry::fromRawId(0);
}

// ---- Flat worlds (Java FlatChunkGenerator + FixedBiomeSource) ----
// When the active generator type is Flat every column uses the configured
// biome and the layer stack instead of noise terrain. The biome name is
// resolved once per settings change; the definition reference is stable
// (BiomeRegistry is a static table).
const gen::BiomeDefinition* flatWorldBiome() {
    // Flat worlds force the preset biome; the single-biome buffet
    // generators force their fixed biome the same way (Java
    // FixedBiomeSource). Debug worlds use FixedBiomeSource(PLAINS).
    const std::string name = ::world::activeForcedWorldBiome();
    if (name.empty()) {
        if (!::world::activeIsDebugWorld()) return nullptr;
        static const gen::BiomeDefinition* debugPlains = nullptr;
        if (!debugPlains)
            debugPlains = &gen::BiomeRegistry::fromName("minecraft:plains");
        return debugPlains;
    }
    static std::mutex mu;
    static std::string cachedName;
    static const gen::BiomeDefinition* cached = nullptr;
    {
        std::lock_guard<std::mutex> lock(mu);
        if (cached && cachedName == name) return cached;
    }
    const gen::BiomeDefinition& def = gen::BiomeRegistry::fromName(name);
    {
        std::lock_guard<std::mutex> lock(mu);
        cachedName = name;
        cached = &def;
    }
    return cached;
}

// Topmost non-air cell of the flat layer stack — the flat world's
// heightmap answer (Java WORLD_SURFACE_WG / OCEAN_FLOOR_WG coincide on a
// flat column). Returns -2 when the active generator isn't flat (cheap
// atomic check first — this runs per structure anchor), -1 when every
// layer is air (e.g. the "the_void" preset).
int flatColumnTopY() {
    if (!::world::activeIsFlatWorld()) return -2;
    const world::WorldGenSettings settings = ::world::activeWorldGenSettings();
    int y = 0;
    int top = -1;
    for (const world::FlatLayer& layer : settings.flat.layers) {
        // Java FlatChunkGeneratorLayer stores a full blockstate string;
        // "name[prop=..]" resolves to the base block's default state.
        const std::size_t bracket = layer.block.find('[');
        const std::string name = bracket == std::string::npos
            ? layer.block : layer.block.substr(0, bracket);
        const std::uint16_t id = block::Blocks::contains(name)
            ? static_cast<std::uint16_t>(block::Blocks::stateId(name, {})) : 0;
        for (int i = 0; i < layer.height && y + i < 256; ++i)
            if (id != 0) top = y + i;
        y += layer.height;
    }
    return top;
}

// Java FlatChunkGenerator.populateNoise: fill the volume bottom-up with
// the configured layer stack; everything above the last layer stays air.
// Bedrock only exists when a preset layer names it (unlike the noise
// path, which forces y=0 bedrock in the surface pass).
void fillFlatChunkLayers(std::vector<std::uint16_t>& blocks, int W, int D,
                         int minY, int H,
                         const std::vector<world::FlatLayer>& layers) {
    int y = minY;
    for (const world::FlatLayer& layer : layers) {
        const std::size_t bracket = layer.block.find('[');
        const std::string name = bracket == std::string::npos
            ? layer.block : layer.block.substr(0, bracket);
        const std::uint16_t id = block::Blocks::contains(name)
            ? static_cast<std::uint16_t>(block::Blocks::stateId(name, {})) : 0;
        for (int dy = 0; dy < layer.height && y + dy < minY + H; ++dy) {
            if (y + dy < minY) continue;
            const int by = y + dy;
            for (int bz = 0; bz < D; ++bz)
                for (int bx = 0; bx < W; ++bx)
                    blocks[(static_cast<std::size_t>(by - minY) * D + bz) * W + bx] = id;
        }
        y += layer.height;
    }
}

// ---- Debug world (Java DebugChunkGenerator) ----
// Every column gets a barrier at y=60; columns with positive odd
// world X/Z show one block state at y=70 from the debug grid
// (x/2 * X_SIDE + z/2 into the all-states list). Everything else is
// air — no noise, caves, surface, structures or decorations.
void fillDebugChunkBlocks(std::vector<std::uint16_t>& blocks, int originX, int originZ,
                          int W, int D, int minY, int H) {
    // Snapshot the state list once — the registry gains runtime state
    // variants during play, but Java's BLOCK_STATES is fixed at load.
    // allStateIds() materializes every block's full property domain,
    // the analogue of Java's StateManager.getStates() flattening.
    static const std::vector<std::uint16_t> states = [] {
        return block::Blocks::allStateIds();
    }();
    const int n = static_cast<int>(states.size());
    const int xSide = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(n))));
    const int zSide = static_cast<int>(std::ceil(static_cast<double>(n) / xSide));
    const std::uint16_t barrierId = [] {
        if (block::Blocks::contains("minecraft:barrier"))
            return static_cast<std::uint16_t>(
                block::Blocks::fromName("minecraft:barrier").id);
        return static_cast<std::uint16_t>(block::BlockId::BEDROCK);
    }();
    auto set = [&](int wx, int wy, int wz, std::uint16_t id) {
        if (wy < minY || wy >= minY + H) return;
        const int lx = wx - originX, lz = wz - originZ;
        if (lx < 0 || lx >= W || lz < 0 || lz >= D) return;
        blocks[(static_cast<std::size_t>(wy - minY) * D + lz) * W + lx] = id;
    };
    for (int lz = 0; lz < D; ++lz) {
        for (int lx = 0; lx < W; ++lx) {
            const int wx = originX + lx, wz = originZ + lz;
            set(wx, 60, wz, barrierId);
            if (wx <= 0 || wz <= 0 || wx % 2 == 0 || wz % 2 == 0) continue;
            const int x = wx / 2, z = wz / 2;
            if (x > xSide || z > zSide) continue;
            const int i = std::abs(x * xSide + z);
            if (i < n) set(wx, 70, wz, states[static_cast<std::size_t>(i)]);
        }
    }
}

const gen::BiomeDefinition& biomeAtNoiseGen(std::int64_t seed, int x, int z) {
    if (const gen::BiomeDefinition* flat = flatWorldBiome()) return *flat;
    return biomeDefForId(gen::layeredBiomes(seed)->noiseGen(x, z));
}

const gen::BiomeDefinition& biomeAtCell(std::int64_t seed, int x, int z) {
    if (const gen::BiomeDefinition* flat = flatWorldBiome()) return *flat;
    return biomeDefForId(gen::layeredBiomes(seed)->cell(x, z));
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
        std::int64_t seed, OPN& depthSampler,
        int noiseX, int noiseZ) {
    float wScale = 0, wDepth = 0, wTotal = 0;
    const float centerDepth =
        biomeAtNoiseGen(seed, noiseX, noiseZ).baseHeight;

    for (int k = -2; k <= 2; ++k) {
        for (int l = -2; l <= 2; ++l) {
            const gen::BiomeDefinition& b =
                biomeAtNoiseGen(seed, noiseX + k, noiseZ + l);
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
                               std::int64_t seed, OPN& depthS) {
    auto tnr0 = std::chrono::steady_clock::now();
    const NoiseRange nr = computeNoiseRange(seed, depthS, x, z);
    if (g_profileChunks) g_profNoiseRangeUs += std::chrono::duration_cast<
        std::chrono::microseconds>(std::chrono::steady_clock::now() - tnr0).count();
    const double depth = nr.depth;
    const double scale = nr.scale;

    const double topFadeStart = static_cast<double>(NSY - 4);   // method_16409 = NSY-4 = 28
    const double botFadeEnd   = 0.0;                             // method_16410 = 0

    auto t3d0 = std::chrono::steady_clock::now();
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
    if (g_profileChunks) g_profNoise3DUs += std::chrono::duration_cast<
        std::chrono::microseconds>(std::chrono::steady_clock::now() - t3d0).count();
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
    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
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

// Carver.isPositionExcluded — CaveCarver flattens the bottom of each
// ellipsoid; RavineCarver stretches horizontally per-Y and divides fy by 6.
bool carvePositionExcluded(double fx, double fy, double fz) {
    return fy <= -0.7 || fx * fx + fy * fy + fz * fz >= 1.0;
}

struct CaveCarver {
    CarveVolume& vol;
    int tCX, tCZ;                 // target chunk coords (carveRegion clamps here)
    std::uint16_t lava;
    std::vector<std::uint64_t> mask; // 16*16*256 bits, chunk-local
    // RavineCarver state: per-Y horizontal stretch table + mode flag.
    bool ravineMode = false;
    std::array<float, 1024> stretch{};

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
                    if (isExcluded(f, h, g, s)) continue;
                    carveAtPoint(p, s, r, o, q, touchedGrass);
                }
            }
        }
    }

    // Carver.isPositionExcluded — CaveCarver flattens the bottom of each
    // ellipsoid; RavineCarver stretches horizontally per-Y and divides fy by 6.
    bool isExcluded(double fx, double fy, double fz, int wy) const {
        if (!ravineMode) return carvePositionExcluded(fx, fy, fz);
        return (fx * fx + fz * fz) * stretch[wy - 1] + fy * fy / 6.0 >= 1.0;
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

    // RavineCarver.carveRavine — tall slot canyons that breach the surface.
    void carveRavine(std::int64_t seed, double x, double y, double z,
                     float baseWidth, float xzAngle, float yAngle,
                     int branch, int branchCount, double heightWidthRatio) {
        Random random(seed);
        ravineMode = true;
        float f = 1.0f;
        for (int i = 0; i < 256; ++i) {
            if (i == 0 || random.nextInt(3) == 0)
                f = 1.0f + random.nextFloat() * random.nextFloat();
            stretch[i] = f * f;
        }
        float g = 0.0f, h = 0.0f;
        for (int j = branch; j < branchCount; ++j) {
            double d = 1.5 + std::sin(static_cast<float>(j) * static_cast<float>(M_PI) /
                                      static_cast<float>(branchCount)) * baseWidth;
            double e = d * heightWidthRatio;
            d *= random.nextFloat() * 0.25 + 0.75;
            e *= random.nextFloat() * 0.25 + 0.75;
            const float ck = std::cos(yAngle);
            const float sl = std::sin(yAngle);
            x += std::cos(xzAngle) * ck;
            y += sl;
            z += std::sin(xzAngle) * ck;
            yAngle *= 0.7f;
            yAngle += h * 0.05f;
            xzAngle += g * 0.05f;
            h *= 0.8f;
            g *= 0.5f;
            h += (random.nextFloat() - random.nextFloat()) * random.nextFloat() * 2.0f;
            g += (random.nextFloat() - random.nextFloat()) * random.nextFloat() * 4.0f;
            if (random.nextInt(4) == 0) continue;
            if (!canCarveBranch(x, z, j, branchCount, baseWidth)) break;
            carveRegion(seed, x, y, z, d, e);
        }
        ravineMode = false;
    }

    // RavineCarver.carve — one ravine attempt per qualifying origin chunk.
    void carveRavineOriginChunk(int oCX, int oCZ, Random& rng) {
        constexpr int n = (4 * 2 - 1) * 16;
        const double sx = oCX * 16 + rng.nextInt(16);
        const double sy = rng.nextInt(rng.nextInt(40) + 8) + 20;
        const double sz = oCZ * 16 + rng.nextInt(16);
        const float ang = rng.nextFloat() * static_cast<float>(M_PI * 2.0);
        const float yang = (rng.nextFloat() - 0.5f) * 2.0f / 8.0f;
        const float wid = (rng.nextFloat() * 2.0f + rng.nextFloat()) * 2.0f;
        const int len = n - rng.nextInt(n / 4);
        carveRavine(rng.nextLong(), sx, sy, sz, wid, ang, yang, 0, len, 3.0);
    }
};

// ChunkGenerator.carve — for target chunk (tCX,tCZ), run carvers for every
// origin chunk in the 17x17 neighborhood. Java iterates the AIR-step carver
// list per origin chunk: CAVE (index 0, p=0.14285715) then CANYON/RavineCarver
// (index 1, p=0.02), each seeded via setStructureSeed(seed + carverIndex, x, z).
// Land and ocean biomes share these two AIR carvers (ocean only differs for
// cave probability 0.06666667, which we apply uniformly as before).
void carveTargetChunk(CarveVolume& vol, int tCX, int tCZ, std::int64_t worldSeed) {
    CaveCarver carver{vol, tCX, tCZ, lavaBlockId(), {}};
    carver.mask.assign(CaveCarver::MASK_WORDS, 0);
    Random rng;
    for (int ox = tCX - 8; ox <= tCX + 8; ++ox) {
        for (int oz = tCZ - 8; oz <= tCZ + 8; ++oz) {
            // Carver index 0: CaveCarver.
            setStructureSeed(rng, worldSeed + 0, ox, oz);
            if (rng.nextFloat() <= 0.14285715f) carver.carveOriginChunk(ox, oz, rng);
            // Carver index 1: RavineCarver (CANYON).
            setStructureSeed(rng, worldSeed + 1, ox, oz);
            if (rng.nextFloat() <= 0.02f) carver.carveRavineOriginChunk(ox, oz, rng);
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
    auto floorDiv = [](int v, int d) {
        const int q = v / d;
        return (v % d != 0 && (v < 0) != (d < 0)) ? q - 1 : q;
    };
    const int cx0 = floorDiv(originX, 16), cx1 = floorDiv(originX + W - 1, 16);
    const int cz0 = floorDiv(originZ, 16), cz1 = floorDiv(originZ + D - 1, 16);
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
                const std::vector<int>& floorMap,
                int originX, int originZ, int W, int D, int minY, int H,
                std::int64_t seed, int seaLevel) {

    // ---------------------------------------------------------------
    // Trees must be seeded per FIXED 16×16 chunk, not per snapshot.
    // If we seed from originX/W the seed changes every rechunk, which
    // moves trees around.  Instead we iterate over every 16×16 chunk
    // that overlaps this snapshot and seed each one from its immutable
    // world chunk coordinates (matches Java ChunkRandom.setSeed).
    // ---------------------------------------------------------------
    constexpr int CHUNK = 16;
    auto floorDiv = [](int v, int d) {
        const int q = v / d;
        return (v % d != 0 && (v < 0) != (d < 0)) ? q - 1 : q;
    };

    const int chunkX0 = floorDiv(originX, CHUNK);
    const int chunkZ0 = floorDiv(originZ, CHUNK);
    const int chunkX1 = floorDiv(originX + W - 1, CHUNK);
    const int chunkZ1 = floorDiv(originZ + D - 1, CHUNK);

    for (int cx = chunkX0; cx <= chunkX1; ++cx) {
        for (int cz = chunkZ0; cz <= chunkZ1; ++cz) {
            // World block origin of this chunk
            const int cwx = cx * CHUNK;
            const int cwz = cz * CHUNK;

            // Biome at chunk centre (Java biome array = cell-scaled sampler)
            const gen::BiomeDefinition& cb =
                biomeAtCell(seed, cwx + CHUNK/2, cwz + CHUNK/2);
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
                if (surf < seaLevel || surf + 10 >= minY + H) continue;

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

// ---- Ore generation -----------------------------------------------------
// Java-style ore features: per-chunk attempt counts, low-biased Y
// (nextInt(nextInt(range)+1) like the carvers), and compact random-walk
// veins that only replace stone. Seeded per fixed 16x16 chunk exactly
// like placeTrees so results are snapshot-independent.
// ---- Decoration pass -----------------------------------------------------
// Port of Java's DefaultBiomeFeatures VEGETAL_DECORATION + SPRINGS + DISKS
// features. Per-chunk attempt counts mirror the Java decorator configs;
// positions are seeded per fixed 16x16 chunk like placeTrees so
// results are snapshot-independent. Chunk-centre biome selects the feature
// set (same approximation placeTrees already uses).

struct DecorCfg {
    int grass = 0;          // tall_grass / fern (Feature.GRASS / TAIGA_GRASS)
    int flowers = 0;        // Feature.DEFAULT_FLOWER / PLAIN_FLOWER
    int forestFlowers = 0;  // Feature.GENERAL_FOREST_FLOWER (lilac/rose/peony)
    int mushrooms = 0;      // Feature.BUSH brown mushroom
    int redMushrooms = 0;   // Feature.BUSH red mushroom
    int deadBush = 0;       // Feature.DEAD_BUSH
    int waterLily = 0;      // Feature.WATERLILY (lily pad)
    int tallGrass = 0;      // Feature.DOUBLE_PLANT tall_grass
    int cactus = 0;         // Feature.CACTUS
    int reed = 0;           // Feature.REED (sugar cane)
    int seagrass = 0;       // Feature.SEAGRASS
    int kelp = 0;           // Feature.KELP
    int snow = 0;           // snow layer cover (snowy biomes)
    int pumpkinChance = 0;  // 1/N per chunk -> one pumpkin (Feature.PUMPKIN)
    int melonChance = 0;    // 1/N per chunk -> one melon (Feature.MELON)
    bool taiga = false;     // fern-heavy grass (TAIGA_GRASS)
    bool swampFlowers = false;
};

DecorCfg decorCfg(const std::string& n) {
    DecorCfg c;
    if (n == "ocean" || n == "deep_ocean" || n == "warm_ocean" ||
        n == "lukewarm_ocean" || n == "deep_warm_ocean" ||
        n == "deep_lukewarm_ocean") {
        c.seagrass = 24; c.reed = 0;
        return c;
    }
    if (n == "cold_ocean" || n == "deep_cold_ocean" ||
        n == "frozen_ocean" || n == "deep_frozen_ocean") {
        c.kelp = 10; c.seagrass = 8;
        return c;
    }
    if (n == "river" || n == "frozen_river") return c;
    if (n.find("desert") != std::string::npos) {
        // addDesertVegetation: reed 60, pumpkin 1/32, cactus 10
        // addDesertDeadBushes: dead bush 2
        c.deadBush = n == "desert_lakes" ? 1 : 2;
        c.cactus = 10; c.reed = 30; c.pumpkinChance = 32;
        return c;
    }
    if (n.find("badlands") != std::string::npos) {
        // addBadlandsVegetation: reed 13, pumpkin 1/32, cactus 5
        // addBadlandsGrass: grass 1, dead bush 20
        c.grass = 1; c.deadBush = 20; c.cactus = 5; c.reed = 13;
        c.pumpkinChance = 32;
        return c;
    }
    if (n.find("swamp") != std::string::npos) {
        // addSwampFeatures + addSwampVegetation
        c.waterLily = 4; c.grass = 5; c.flowers = 1; c.swampFlowers = true;
        c.mushrooms = 2; c.redMushrooms = 1; c.deadBush = 1; c.reed = 20;
        c.pumpkinChance = 32;
        return c;
    }
    if (n.find("mushroom_field") != std::string::npos) {
        // addMushroomFieldsFeatures
        c.mushrooms = 4; c.redMushrooms = 2; c.grass = 1; c.flowers = 1;
        return c;
    }
    if (n.find("jungle") != std::string::npos) {
        // addJungleVegetation: melon 1, vines (skipped)
        c.melonChance = 2; c.flowers = 2; c.mushrooms = 2; c.grass = 3;
        c.reed = 4; c.pumpkinChance = 32;
        return c;
    }
    if (n.find("savanna") != std::string::npos) {
        // addSavannaGrass 20, addSavannaTallGrass 7, dead bush 1,
        // addDefaultVegetation reed 10 pumpkin 1/32
        if (n.find("shattered") != std::string::npos) {
            c.grass = 5; c.deadBush = 2; c.flowers = 1;
        } else {
            c.grass = 20; c.tallGrass = 7; c.deadBush = 1; c.flowers = 1;
        }
        c.reed = 6; c.pumpkinChance = 32;
        return c;
    }
    if (n.find("taiga") != std::string::npos) {
        // addTaigaGrass / addGiantTaigaGrass: grass 1-7, dead bush 1,
        // brown 1/4 red 1/8 mushrooms -> attempts 1
        c.taiga = true; c.grass = n.find("giant") != std::string::npos ? 7 : 1;
        c.mushrooms = 1; c.redMushrooms = 1; c.deadBush = 1; c.flowers = 1;
        if (n.find("snowy") != std::string::npos) c.snow = 40;
        return c;
    }
    if (n.find("snowy") != std::string::npos || n == "ice_spikes") {
        c.snow = 40; c.mushrooms = 1;
        return c;
    }
    if (n.find("flower_forest") != std::string::npos) {
        // addForestFlowers 5 + addExtraDefaultFlowers 4 + forest grass 2
        c.flowers = 4; c.forestFlowers = 5; c.grass = 2; c.mushrooms = 1;
        c.reed = 4; c.pumpkinChance = 32;
        return c;
    }
    if (n.find("forest") != std::string::npos || n == "wooded_hills" ||
        n.find("birch") != std::string::npos || n == "dark_forest" ||
        n == "dark_forest_hills") {
        // addForestFlowers + addForestGrass + addDefaultVegetation
        c.flowers = 4; c.forestFlowers = 5; c.grass = 2; c.mushrooms = 1;
        c.redMushrooms = n.find("dark") != std::string::npos ? 2 : 0;
        c.reed = 10; c.pumpkinChance = 32;
        return c;
    }
    if (n.find("mountain") != std::string::npos || n == "stone_shore" ||
        n.find("gravelly") != std::string::npos || n == "beach" ||
        n.find("wooded_badlands") != std::string::npos) {
        c.grass = 1; c.flowers = 1; c.mushrooms = 1; c.reed = 4;
        c.pumpkinChance = 32;
        if (n.find("snowy") != std::string::npos) c.snow = 40;
        return c;
    }
    // Default (plains, sunflower_plains, etc.): addDefaultFlowers 2,
    // grass 1, default mushrooms, vegetation reed 10 pumpkin 1/32.
    c.grass = 2; c.flowers = n == "sunflower_plains" ? 6 : 2;
    c.mushrooms = 1; c.redMushrooms = 1; c.tallGrass = 3;
    c.reed = 10; c.pumpkinChance = 32;
    return c;
}

// Flower pools — Java's FlowerFeature / Biome flower lists.
const char* const kDefaultFlowers[] = {
    "minecraft:dandelion", "minecraft:poppy", "minecraft:cornflower",
    "minecraft:azure_bluet", "minecraft:orange_tulip", "minecraft:white_tulip",
    "minecraft:pink_tulip", "minecraft:oxeye_daisy", "minecraft:lily_of_the_valley",
    "minecraft:allium", "minecraft:blue_orchid"};
const char* const kPlainsFlowers[] = {
    "minecraft:sunflower", "minecraft:poppy", "minecraft:dandelion",
    "minecraft:azure_bluet", "minecraft:orange_tulip", "minecraft:white_tulip",
    "minecraft:pink_tulip", "minecraft:oxeye_daisy", "minecraft:cornflower",
    "minecraft:lily_of_the_valley", "minecraft:allium", "minecraft:blue_orchid"};
const char* const kTaigaFlowers[] = {
    "minecraft:allium", "minecraft:blue_orchid", "minecraft:oxeye_daisy",
    "minecraft:cornflower"};
const char* const kSwampFlowers[] = {
    "minecraft:blue_orchid", "minecraft:allium", "minecraft:oxeye_daisy"};
const char* const kForestDouble[] = {
    "minecraft:lilac", "minecraft:rose_bush", "minecraft:peony"};

struct DecorIds {
    std::uint16_t shortGrass, tallGrassLower, tallGrassUpper,
        largeFernLower, largeFernUpper, fern,
        brownMushroom, redMushroom, deadBush, lilyPad, cactus, sugarCane,
        seagrass, kelp, kelpPlant, snow, pumpkin, melon, water, lava;
    bool loaded = false;
};
DecorIds gD;

void loadDecorIds() {
    if (gD.loaded) return;
    static std::mutex m;
    std::lock_guard<std::mutex> lock(m);
    if (gD.loaded) return;
    gD.loaded = true;
    gD.shortGrass = blockIdOf("minecraft:grass");
    gD.tallGrassLower = static_cast<std::uint16_t>(block::Blocks::stateId(
        "minecraft:tall_grass", {{"half", "lower"}}));
    gD.tallGrassUpper = static_cast<std::uint16_t>(block::Blocks::stateId(
        "minecraft:tall_grass", {{"half", "upper"}}));
    gD.largeFernLower = static_cast<std::uint16_t>(block::Blocks::stateId(
        "minecraft:large_fern", {{"half", "lower"}}));
    gD.largeFernUpper = static_cast<std::uint16_t>(block::Blocks::stateId(
        "minecraft:large_fern", {{"half", "upper"}}));
    gD.fern = blockIdOf("minecraft:fern");
    gD.brownMushroom = blockIdOf("minecraft:brown_mushroom");
    gD.redMushroom = blockIdOf("minecraft:red_mushroom");
    gD.deadBush = blockIdOf("minecraft:dead_bush");
    gD.lilyPad = blockIdOf("minecraft:lily_pad");
    gD.cactus = blockIdOf("minecraft:cactus");
    gD.sugarCane = blockIdOf("minecraft:sugar_cane");
    gD.seagrass = blockIdOf("minecraft:seagrass");
    gD.kelp = blockIdOf("minecraft:kelp");
    gD.kelpPlant = blockIdOf("minecraft:kelp_plant");
    gD.snow = blockIdOf("minecraft:snow");
    gD.pumpkin = blockIdOf("minecraft:pumpkin");
    gD.melon = blockIdOf("minecraft:melon");
    gD.water = blockIdOf("minecraft:water");
    gD.lava = lavaBlockId();
}

// Separate pools kept as static id arrays resolved lazily.
struct FlowerPools {
    std::array<std::uint16_t, 16> def{}, pln{}, taiga{}, swamp{};
    bool loaded = false;
    void load() {
        if (loaded) return;
        static std::mutex m;
        std::lock_guard<std::mutex> lock(m);
        if (loaded) return;
        loaded = true;
        auto fill = [](std::array<std::uint16_t,16>& dst, const char* const* src, int n) {
            for (int i = 0; i < n; ++i) dst[i] = blockIdOf(src[i]);
        };
        fill(def, kDefaultFlowers, 11);
        fill(pln, kPlainsFlowers, 12);
        fill(taiga, kTaigaFlowers, 4);
        fill(swamp, kSwampFlowers, 3);
    }
};
FlowerPools gPools;

inline std::uint16_t pickFlower(Random& rng, const std::string& biomeName) {
    const std::array<std::uint16_t,16>* pool = &gPools.def;
    int n = 11;
    if (biomeName == "sunflower_plains" || biomeName == "plains") {
        pool = &gPools.pln; n = 12;
    } else if (biomeName.find("taiga") != std::string::npos) {
        pool = &gPools.taiga; n = 4;
    } else if (biomeName.find("swamp") != std::string::npos) {
        pool = &gPools.swamp; n = 3;
    }
    // Try a few times to land on a nonzero id (missing blocks -> 0).
    for (int i = 0; i < 4; ++i) {
        const std::uint16_t id = (*pool)[rng.nextInt(n)];
        if (id) return id;
    }
    return 0;
}

void placeDecorations(BlockVol& blocks,
                      const std::vector<int>& worldSurf,
                      const std::vector<int>& oceanFloor,
                      int originX, int originZ, int W, int D,
                      int minY, int H, std::int64_t seed, int seaLevel) {
    if (!gD.loaded) { loadDecorIds(); gPools.load(); }

    constexpr int CHUNK = 16;
    auto floorDiv = [](int v, int d) {
        const int q = v / d;
        return (v % d != 0 && (v < 0) != (d < 0)) ? q - 1 : q;
    };
    auto at = [&](int lx, int ly, int lz) -> std::uint16_t {
        if (lx < 0 || lx >= W || lz < 0 || lz >= D ||
            ly < minY || ly >= minY + H) return 0;
        return blocks[(static_cast<std::size_t>(ly - minY) * D + lz) * W + lx];
    };
    auto set = [&](int lx, int ly, int lz, std::uint16_t id) {
        if (lx < 0 || lx >= W || lz < 0 || lz >= D ||
            ly < minY || ly >= minY + H) return;
        blocks[(static_cast<std::size_t>(ly - minY) * D + lz) * W + lx] = id;
    };

    const int chunkX0 = floorDiv(originX, CHUNK);
    const int chunkZ0 = floorDiv(originZ, CHUNK);
    const int chunkX1 = floorDiv(originX + W - 1, CHUNK);
    const int chunkZ1 = floorDiv(originZ + D - 1, CHUNK);

    // Ground blocks vegetation may sit on (Java's canSustain checks,
    // approximated by the surface-block families).
    auto isGrassGround = [](std::uint16_t id) {
        const block::BlockId b = static_cast<block::BlockId>(id);
        return b == block::BlockId::GRASS_BLOCK || b == block::BlockId::DIRT ||
               b == block::BlockId::PODZOL || b == block::BlockId::COARSE_DIRT ||
               b == block::BlockId::MYCELIUM;
    };
    auto isSand = [](std::uint16_t id) {
        const block::BlockId b = static_cast<block::BlockId>(id);
        return b == block::BlockId::SAND || b == block::BlockId::RED_SAND ||
               b == block::BlockId::SANDSTONE;
    };
    auto isStoneFamily = [](std::uint16_t id) {
        const block::BlockId b = static_cast<block::BlockId>(id);
        return b == block::BlockId::STONE || b == block::BlockId::GRANITE ||
               b == block::BlockId::DIORITE || b == block::BlockId::ANDESITE;
    };

    for (int cx = chunkX0; cx <= chunkX1; ++cx) {
        for (int cz = chunkZ0; cz <= chunkZ1; ++cz) {
            const int cwx = cx * CHUNK;
            const int cwz = cz * CHUNK;
            // Distinct salt so decoration RNG doesn't alias tree/ore streams.
            Random rng(seed
                + static_cast<std::int64_t>(cx) * 341873128712LL
                + static_cast<std::int64_t>(cz) * 132897987541LL
                + static_cast<std::int64_t>(0x9E3779B97F4A7C15ULL));

            const std::string& bname =
                biomeAtCell(seed, cwx + CHUNK / 2, cwz + CHUNK / 2).name;
            const DecorCfg cfg = decorCfg(bname);

            // -- Feature.SPRING_FEATURE (water 50, lava 20 attempts) --
            // Java SpringFeature.generate: the cell must be air or natural
            // stone, stone above and below, and exactly 3 stone + 1 air
            // horizontal neighbours — the fluid fills the pocket and then
            // flows out through the air side via the fluid tick scheduler.
            // Y is low-biased like the Java range decorators; lava springs
            // stay deep (y 8..64).
            for (int s = 0; s < 70; ++s) {
                const bool lava = s >= 50;
                const int wx = cwx + rng.nextInt(CHUNK);
                const int wz = cwz + rng.nextInt(CHUNK);
                const int yr = lava ? 56 : 248;
                const int wy = 8 + rng.nextInt(rng.nextInt(yr) + 8);
                const int lx = wx - originX, lz = wz - originZ;
                if (lx < 0 || lx >= W || lz < 0 || lz >= D) continue;
                if (!isStoneFamily(at(lx, wy + 1, lz)) ||
                    !isStoneFamily(at(lx, wy - 1, lz))) continue;
                const std::uint16_t cur = at(lx, wy, lz);
                if (cur != 0 && !isStoneFamily(cur)) continue;
                int stoneSides = 0, airSides = 0;
                static const int kSide[4][2] = {
                    {0,-1},{0,1},{-1,0},{1,0}}; // west east north south
                for (const auto& d : kSide) {
                    const std::uint16_t n = at(lx + d[0], wy, lz + d[1]);
                    if (isStoneFamily(n)) ++stoneSides;
                    else if (n == 0) ++airSides;
                }
                if (stoneSides != 3 || airSides != 1) continue;
                set(lx, wy, lz, lava ? gD.lava : gD.water);
            }

            // NOTE: lakes, ores and disks are placed by the vanilla
            // feature pass (generateVanillaFeatures) — the old custom
            // LAKE_LAVA blob and DISK sections were removed to avoid
            // double placement.

            // -- Vegetation (VEGETAL_DECORATION) --
            auto tryGroundPlant = [&](int attempts, int kind) {
                // kind: 0 grass/fern, 1 flower, 2 forest double, 3 mushroom,
                // 4 red mushroom, 5 dead bush, 6 pumpkin, 7 melon,
                // 8 snow layer, 9 tall grass double
                for (int a = 0; a < attempts; ++a) {
                    const int wx = cwx + rng.nextInt(CHUNK);
                    const int wz = cwz + rng.nextInt(CHUNK);
                    const int lx = wx - originX, lz = wz - originZ;
                    if (lx < 0 || lx >= W || lz < 0 || lz >= D) continue;
                    const int surf =
                        Heightmap::getSurface(oceanFloor, lx, lz, W);
                    if (surf < minY || surf + 2 >= minY + H) continue;
                    const std::uint16_t ground = at(lx, surf, lz);
                    const std::uint16_t cell = at(lx, surf + 1, lz);
                    if (cell != 0) continue;

                    std::uint16_t id = 0;
                    switch (kind) {
                    case 0: // short grass / fern
                        if (!isGrassGround(ground)) break;
                        id = (cfg.taiga && rng.nextBoolean()) ||
                             (!cfg.taiga && rng.nextInt(5) == 0)
                                 ? gD.fern : gD.shortGrass;
                        break;
                    case 1: // flower
                        if (!isGrassGround(ground)) break;
                        id = pickFlower(rng, bname);
                        break;
                    case 2: // forest double plant (lilac/rose/peony)
                        if (!isGrassGround(ground) || at(lx, surf+2, lz) != 0)
                            break;
                        {
                            const char* dn = kForestDouble[rng.nextInt(3)];
                            set(lx, surf + 1, lz, static_cast<std::uint16_t>(
                                block::Blocks::stateId(dn, {{"half", "lower"}})));
                            set(lx, surf + 2, lz, static_cast<std::uint16_t>(
                                block::Blocks::stateId(dn, {{"half", "upper"}})));
                        }
                        break;
                    case 3: // brown mushroom
                        if (ground != static_cast<std::uint16_t>(
                                block::BlockId::GRASS_BLOCK) &&
                            ground != static_cast<std::uint16_t>(
                                block::BlockId::MYCELIUM) &&
                            ground != static_cast<std::uint16_t>(
                                block::BlockId::PODZOL) &&
                            ground != static_cast<std::uint16_t>(
                                block::BlockId::DIRT)) break;
                        id = gD.brownMushroom;
                        break;
                    case 4: // red mushroom
                        if (ground != static_cast<std::uint16_t>(
                                block::BlockId::GRASS_BLOCK) &&
                            ground != static_cast<std::uint16_t>(
                                block::BlockId::MYCELIUM) &&
                            ground != static_cast<std::uint16_t>(
                                block::BlockId::PODZOL)) break;
                        id = gD.redMushroom;
                        break;
                    case 5: // dead bush — sand or terracotta-family ground
                        if (!isSand(ground)) {
                            const std::string& gn =
                                block::Blocks::fromRawId(ground).name;
                            if (gn.find("terracotta") == std::string::npos &&
                                gn.find("red_sand") == std::string::npos)
                                break;
                        }
                        id = gD.deadBush;
                        break;
                    case 6: // pumpkin
                        if (!isGrassGround(ground)) break;
                        id = gD.pumpkin;
                        break;
                    case 7: // melon
                        if (!isGrassGround(ground)) break;
                        id = gD.melon;
                        break;
                    case 8: // snow layer
                        if (!isGrassGround(ground) && !isSand(ground)) break;
                        id = gD.snow;
                        break;
                    case 9: // double tall grass (taiga may roll large fern)
                        if (!isGrassGround(ground) || at(lx, surf+2, lz) != 0)
                            break;
                        if (cfg.taiga && rng.nextInt(3) == 0) {
                            set(lx, surf + 1, lz, gD.largeFernLower);
                            set(lx, surf + 2, lz, gD.largeFernUpper);
                        } else {
                            set(lx, surf + 1, lz, gD.tallGrassLower);
                            set(lx, surf + 2, lz, gD.tallGrassUpper);
                        }
                        break;
                    }
                    if (id) set(lx, surf + 1, lz, id);
                }
            };

            tryGroundPlant(cfg.grass, 0);
            tryGroundPlant(cfg.flowers, 1);
            tryGroundPlant(cfg.forestFlowers, 2);
            tryGroundPlant(cfg.mushrooms, 3);
            tryGroundPlant(cfg.redMushrooms, 4);
            tryGroundPlant(cfg.deadBush, 5);
            tryGroundPlant(cfg.snow, 8);
            tryGroundPlant(cfg.tallGrass, 9);
            if (cfg.pumpkinChance > 0 && rng.nextInt(cfg.pumpkinChance) == 0)
                tryGroundPlant(1, 6);
            if (cfg.melonChance > 0 && rng.nextInt(cfg.melonChance) == 0)
                tryGroundPlant(1, 7);

            // -- Feature.CACTUS (desert/badlands) --
            for (int a = 0; a < cfg.cactus; ++a) {
                const int wx = cwx + rng.nextInt(CHUNK);
                const int wz = cwz + rng.nextInt(CHUNK);
                const int lx = wx - originX, lz = wz - originZ;
                if (lx < 0 || lx >= W || lz < 0 || lz >= D) continue;
                const int surf = Heightmap::getSurface(oceanFloor, lx, lz, W);
                if (surf < minY || surf + 4 >= minY + H) continue;
                if (at(lx, surf, lz) != static_cast<std::uint16_t>(
                        block::BlockId::SAND)) continue;
                if (at(lx, surf + 1, lz) != 0) continue;
                const int h = 1 + rng.nextInt(3);
                for (int i = 0; i < h; ++i)
                    set(lx, surf + 1 + i, lz, gD.cactus);
            }

            // -- Feature.REED (sugar cane near water) --
            for (int a = 0; a < cfg.reed; ++a) {
                const int wx = cwx + rng.nextInt(CHUNK);
                const int wz = cwz + rng.nextInt(CHUNK);
                const int lx = wx - originX, lz = wz - originZ;
                if (lx < 0 || lx >= W || lz < 0 || lz >= D) continue;
                const int surf = Heightmap::getSurface(oceanFloor, lx, lz, W);
                if (surf < minY || surf + 4 >= minY + H) continue;
                const std::uint16_t ground = at(lx, surf, lz);
                const block::BlockId gb = static_cast<block::BlockId>(ground);
                if (gb != block::BlockId::GRASS_BLOCK &&
                    gb != block::BlockId::DIRT && gb != block::BlockId::SAND &&
                    gb != block::BlockId::SANDSTONE) continue;
                if (at(lx, surf + 1, lz) != 0) continue;
                // ReedFeature.isWaterNearby: water within Chebyshev 2 at
                // the placement level.
                bool nearWater = false;
                for (int dx = -2; !nearWater && dx <= 2; ++dx)
                    for (int dz = -2; !nearWater && dz <= 2; ++dz) {
                        if (dx == 0 && dz == 0) continue;
                        if (at(lx + dx, surf + 1, lz + dz) == gD.water)
                            nearWater = true;
                    }
                if (!nearWater) continue;
                const int h = 1 + rng.nextInt(3);
                for (int i = 0; i < h; ++i)
                    set(lx, surf + 1 + i, lz, gD.sugarCane);
            }

            // -- Feature.WATERLILY (lily pad on swamp water) --
            for (int a = 0; a < cfg.waterLily; ++a) {
                const int wx = cwx + rng.nextInt(CHUNK);
                const int wz = cwz + rng.nextInt(CHUNK);
                const int lx = wx - originX, lz = wz - originZ;
                if (lx < 0 || lx >= W || lz < 0 || lz >= D) continue;
                // Topmost water cell with a solid block below.
                const int top =
                    Heightmap::getSurface(worldSurf, lx, lz, W);
                for (int y = top; y > seaLevel - 8 && y > minY; --y) {
                    if (at(lx, y, lz) != gD.water) break;
                    if (isStoneFamily(at(lx, y - 1, lz)) ||
                        isGrassGround(at(lx, y - 1, lz)) ||
                        isSand(at(lx, y - 1, lz)) ||
                        static_cast<block::BlockId>(at(lx, y-1, lz)) ==
                            block::BlockId::CLAY ||
                        static_cast<block::BlockId>(at(lx, y-1, lz)) ==
                            block::BlockId::GRAVEL ||
                        static_cast<block::BlockId>(at(lx, y-1, lz)) ==
                            block::BlockId::DIRT) {
                        set(lx, y, lz, gD.lilyPad);
                        break;
                    }
                }
            }

            // -- Feature.SEAGRASS (ocean floors) --
            for (int a = 0; a < cfg.seagrass; ++a) {
                const int wx = cwx + rng.nextInt(CHUNK);
                const int wz = cwz + rng.nextInt(CHUNK);
                const int lx = wx - originX, lz = wz - originZ;
                if (lx < 0 || lx >= W || lz < 0 || lz >= D) continue;
                const int surf =
                    Heightmap::getSurface(oceanFloor, lx, lz, W);
                if (surf < minY || surf + 2 >= minY + H) continue;
                if (at(lx, surf + 1, lz) == gD.water &&
                    at(lx, surf + 2, lz) == gD.water)
                    set(lx, surf + 1, lz, gD.seagrass);
            }

            // -- Feature.KELP (cold oceans, taller columns) --
            for (int a = 0; a < cfg.kelp; ++a) {
                const int wx = cwx + rng.nextInt(CHUNK);
                const int wz = cwz + rng.nextInt(CHUNK);
                const int lx = wx - originX, lz = wz - originZ;
                if (lx < 0 || lx >= W || lz < 0 || lz >= D) continue;
                const int surf =
                    Heightmap::getSurface(oceanFloor, lx, lz, W);
                if (surf < minY || surf + 12 >= minY + H) continue;
                if (at(lx, surf + 1, lz) != gD.water) continue;
                const int h = 2 + rng.nextInt(8);
                set(lx, surf + 1, lz, gD.kelp);
                for (int i = 1; i < h && at(lx, surf + 1 + i, lz) == gD.water;
                     ++i)
                    set(lx, surf + 1 + i, lz, gD.kelpPlant);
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
    std::vector<std::uint8_t> bm(static_cast<std::size_t>(W)*D, 1);
    for (int z=0;z<D;++z)
        for (int x=0;x<W;++x)
            bm[static_cast<std::size_t>(z)*W+x]=
                biomeAtCell(seed, originX+x, originZ+z).id;
    return bm;
}

// ============================================================
// FeatureWorld adapter — exposes the chunk's block volume to the
// vanilla Decorator/Feature pipeline (the FeatureWorld contract).
// Coordinates are world-space; accesses outside the volume read as
// air and writes are dropped (Java's per-chunk decoration bounds).
// ============================================================
class VolumeFeatureWorld final : public gen::feature::FeatureWorld {
public:
    VolumeFeatureWorld(std::vector<std::uint16_t>& blocks,
                       int W, int D, int minY, int H,
                       int originX, int originZ, std::int64_t seed,
                       const std::vector<int>& worldSurface,
                       const std::vector<int>& oceanFloor, int seaLevel)
        : blocks_(blocks), W_(W), D_(D), minY_(minY), H_(H),
          originX_(originX), originZ_(originZ), seed_(seed),
          seaLevel_(seaLevel) {
        maps_[0] = worldSurface;
        maps_[1] = oceanFloor;
        maps_[2] = Heightmap::build(blocks_, W_, D_, H_, minY_,
                                  Heightmap::Type::MOTION_BLOCKING);
        maps_[3] = Heightmap::build(blocks_, W_, D_, H_, minY_,
                                  Heightmap::Type::MOTION_BLOCKING_NO_LEAVES);
    }

    std::uint16_t getBlock(int x, int y, int z) const override {
        const int lx = x - originX_, lz = z - originZ_;
        if (lx < 0 || lx >= W_ || lz < 0 || lz >= D_ ||
            y < minY_ || y >= minY_ + H_) return 0;
        return blocks_[(static_cast<std::size_t>(y - minY_) * D_ + lz) * W_ + lx];
    }

    void setBlock(int x, int y, int z, std::uint16_t blockId) override {
        const int lx = x - originX_, lz = z - originZ_;
        if (lx < 0 || lx >= W_ || lz < 0 || lz >= D_ ||
            y < minY_ || y >= minY_ + H_) return;
        blocks_[(static_cast<std::size_t>(y - minY_) * D_ + lz) * W_ + lx] =
            blockId;
    }

    int topY(gen::feature::HeightmapKind kind, int x, int z) const override {
        const std::vector<int>* map = nullptr;
        switch (kind) {
            case gen::feature::HeightmapKind::WORLD_SURFACE_WG: map = &maps_[0]; break;
            case gen::feature::HeightmapKind::OCEAN_FLOOR_WG:  map = &maps_[1]; break;
            case gen::feature::HeightmapKind::MOTION_BLOCKING: map = &maps_[2]; break;
            case gen::feature::HeightmapKind::MOTION_BLOCKING_NO_LEAVES:
                map = &maps_[3]; break;
        }
        const int lx = x - originX_, lz = z - originZ_;
        if (!map || lx < 0 || lx >= W_ || lz < 0 || lz >= D_) return minY_;
        // Java World.getTop = stored heightmap + 1 (first cell above the
        // topmost matching block); Heightmap::getSurface returns the
        // matching block's own Y, so +1 here. Empty column -> minY.
        const int surf = Heightmap::getSurface(*map, lx, lz, W_);
        return surf < minY_ ? minY_ : surf + 1;
    }

    int seaLevel() const override { return seaLevel_; }
    int maxY() const override { return minY_ + H_; }
    int minY() const override { return minY_; }

    const gen::BiomeDefinition& biomeAt(int x, int z) const override {
        return biomeAtCell(seed_, x, z);
    }

    // Approximation of Java's sky light during worldgen: 15 when no
    // light-blocking (solid, non-fluid) block sits above the cell in the
    // column, else 0. Feature predicates only test <=0 / <10 thresholds.
    int skyLight(int x, int y, int z) const override {
        const int lx = x - originX_, lz = z - originZ_;
        if (lx < 0 || lx >= W_ || lz < 0 || lz >= D_) return 0;
        for (int yy = minY_ + H_ - 1; yy > y; --yy) {
            const std::uint16_t id =
                blocks_[(static_cast<std::size_t>(yy - minY_) * D_ + lz) * W_ + lx];
            if (gen::feature::isSolidBlock(id) &&
                !gen::feature::isFluidBlock(id))
                return 0;
        }
        return 15;
    }

private:
    std::vector<std::uint16_t>& blocks_;
    int W_, D_, minY_, H_;
    int originX_, originZ_;
    std::int64_t seed_;
    int seaLevel_ = 63;
    std::array<std::vector<int>, 4> maps_;
};

std::vector<std::uint16_t> ChunkSerializer::generateOverworldChunkBlocks(
        std::int64_t seed, int chunkX, int chunkZ) {
    // 1-chunk margin on every side: feature blobs (lava lakes reach +15
    // from their anchor, neighbor features reach 15 back into this
    // chunk) need the surrounding terrain for validation and writes.
    constexpr int M = 16, CW = 16, W = CW + 2 * M, H = 256;
    const int originX = chunkX * CW - M, originZ = chunkZ * CW - M;
    std::vector<std::uint16_t> vol;
    generateBlockVolumeInto(seed, originX, originZ, W, W, 0, H, vol);
    std::vector<std::uint16_t> out(static_cast<std::size_t>(CW) * CW * H);
    for (int y = 0; y < H; ++y)
        for (int z = 0; z < CW; ++z)
            for (int x = 0; x < CW; ++x)
                out[(static_cast<std::size_t>(y) * CW + z) * CW + x] =
                    vol[(static_cast<std::size_t>(y) * W + M + z) * W + M + x];
    return out;
}

std::vector<std::uint16_t> ChunkSerializer::generateBlockVolume(
        std::int64_t seed,
        int originX, int originZ,
        int W, int D, int minY, int H) {
    std::vector<std::uint16_t> blocks;
    generateBlockVolumeInto(seed, originX, originZ, W, D, minY, H, blocks);
    return blocks;
}

void ChunkSerializer::generateBlockVolumeInto(
        std::int64_t seed,
        int originX, int originZ,
        int W, int D, int minY, int H,
        std::vector<std::uint16_t>& blocks) {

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
    OPN& depthSampler = ts.depthSampler;
    OPN& noiseA = ts.noiseA; OPN& noiseB = ts.noiseB;
    OPN& noiseC = ts.noiseC;
    auto& surfDepth = ts.surfDepth;

    auto profMark = [&](const char* name, auto& t0) {
        if (!g_profileChunks) return;
        auto now = std::chrono::steady_clock::now();
        std::fprintf(stderr, "[chunk-prof] %-16s %8lld us\n", name,
            (long long)std::chrono::duration_cast<std::chrono::microseconds>(now - t0).count());
        t0 = now;
    };
    auto tPhase = std::chrono::steady_clock::now();
    auto tAll = tPhase;

    // Java LevelGeneratorType: a Flat world swaps noise terrain for the
    // configured layer stack and a fixed biome (FixedBiomeSource). Caves,
    // the surface pass and forced bedrock don't apply; heightmaps,
    // structures and biome features still run on the flat column.
    const world::WorldGenSettings activeGen = world::activeWorldGenSettings();
    blocks.assign(static_cast<std::size_t>(W) * D * H, 0u);
    const bool flatWorld = activeGen.type == world::WorldGeneratorType::Flat;
    const bool debugWorld =
        activeGen.type == world::WorldGeneratorType::DebugAllBlockStates;
    const SurfacePreset* preset = surfacePresetForType(activeGen.type);
    const int seaLvl = preset ? preset->seaLevel : SEA_LEVEL;
    std::unique_ptr<SurfaceNoiseSamplers> pts;

    if (flatWorld) {
        fillFlatChunkLayers(blocks, W, D, minY, H, activeGen.flat.layers);
        profMark("flat-layers", tPhase);
    } else if (debugWorld) {
        // Java DebugChunkGenerator: barrier row + block-state grid only.
        fillDebugChunkBlocks(blocks, originX, originZ, W, D, minY, H);
        profMark("debug-blocks", tPhase);
    } else if (preset) {

    // ---- Java 1.16 SurfaceChunkGenerator.populateNoise ----
    // NoiseConfig-parameterized pipeline shared by the single-biome
    // buffet generators (surface/caves/floating_islands presets).
    const ResolvedSurfacePreset R = resolveSurfacePreset(*preset);
    pts = std::make_unique<SurfaceNoiseSamplers>(seed, preset->simplexSurface);
    SurfaceNoiseSamplers& ptsRef = *pts;

    auto fdiv = [](int v, int d) {
        const int q = v / d;
        return (v % d != 0 && (v < 0) != (d < 0)) ? q - 1 : q;
    };
    const int nx0 = fdiv(originX, R.horizRes), nz0 = fdiv(originZ, R.horizRes);
    const int nx1 = fdiv(originX + W - 1, R.horizRes) + 1;
    const int nz1 = fdiv(originZ + D - 1, R.horizRes) + 1;
    const int ncx = nx1 - nx0 + 1, ncz = nz1 - nz0 + 1;
    const int colLen = R.noiseSizeY + 1;
    std::vector<double> pgrid(static_cast<std::size_t>(ncx) * ncz * colLen);
    auto PI = [&](int cx, int cz, int cy) -> std::size_t {
        return (static_cast<std::size_t>(cx) * ncz + cz) * colLen + cy;
    };
    for (int cx = 0; cx < ncx; ++cx) {
        for (int cz = 0; cz < ncz; ++cz) {
            presetSampleNoiseColumn(&pgrid[PI(cx, cz, 0)], nx0 + cx, nz0 + cz,
                                    R, ptsRef, seed);
        }
    }
    profMark("preset-noise-columns", tPhase);

    // Trilinear fill — Java iterates cells then blocks; density>0 →
    // stone, y<seaLevel → water, else air (blocks pre-zeroed = air).
    for (int bz = 0; bz < D; ++bz) {
        const int wz = originZ + bz;
        const int cellZ = fdiv(wz, R.horizRes);
        const int gz = cellZ - nz0;
        const double tz = static_cast<double>(wz - cellZ * R.horizRes) / R.horizRes;
        for (int bx = 0; bx < W; ++bx) {
            const int wx = originX + bx;
            const int cellX = fdiv(wx, R.horizRes);
            const int gx = cellX - nx0;
            const double tx = static_cast<double>(wx - cellX * R.horizRes) / R.horizRes;
            const double* c00 = &pgrid[PI(gx,     gz,     0)];
            const double* c10 = &pgrid[PI(gx + 1, gz,     0)];
            const double* c01 = &pgrid[PI(gx,     gz + 1, 0)];
            const double* c11 = &pgrid[PI(gx + 1, gz + 1, 0)];
            for (int by = 0; by < H; ++by) {
                const int wy = minY + by;
                if (wy < 0 || wy >= preset->height) continue;
                const int cellY = wy / R.vertRes;
                const double ty = static_cast<double>(wy - cellY * R.vertRes) / R.vertRes;
                const double dens = presetDensityAt(c00, c10, c01, c11,
                                                    tx, ty, tz, cellY);
                const std::uint16_t id = presetBlockForDensity(dens, wy, *preset);
                if (id != 0)
                    blocks[(static_cast<std::size_t>(by) * D + bz) * W + bx] = id;
            }
        }
    }
    profMark("preset-trilinear", tPhase);

    presetBuildBedrock(blocks, originX, originZ, W, D, minY, H, *preset);
    profMark("preset-bedrock", tPhase);

    carveCaves(blocks, originX, originZ, W, D, minY, H, seed);
    profMark("cave-carving", tPhase);

    } else {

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
                              seed, depthSampler);
            for (int cy = 0; cy < colLen; ++cy)
                noiseGrid[NI(cx, cz, cy)] = col[cy];
        }
    }

    profMark("noise-columns", tPhase);
    if (g_profileChunks)
        std::fprintf(stderr, "[chunk-prof]   noiseRange=%lldus noise3D=%lldus\n",
                     g_profNoiseRangeUs, g_profNoise3DUs);
    g_profNoiseRangeUs = g_profNoise3DUs = 0;

    // ---- Trilinear interpolation → populate blocks ----
    // Java populateNoise: iterates noiseSizeX × noiseSizeZ × noiseSizeY cells,
    // each cell is HRES×HRES×VRES blocks.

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

    profMark("trilinear-fill", tPhase);

    // ---- Cave carving (before heightmaps so carved terrain is measured) ----
    carveCaves(blocks, originX, originZ, W, D, minY, H, seed);
    profMark("cave-carving", tPhase);

    } // terrain fill (flat / debug / preset / legacy noise)

    // ---- Heightmaps ----
    const std::vector<int> worldSurface =
        Heightmap::build(blocks, W, D, H, minY, Heightmap::Type::WORLD_SURFACE_WG);
    const std::vector<int> oceanFloor =
        Heightmap::build(blocks, W, D, H, minY, Heightmap::Type::OCEAN_FLOOR_WG);

    // ---- buildSurface  (biome surface layering) ----
    // Flat worlds skip this: the layer stack already placed every block
    // and bedrock only exists when a preset layer names it. Debug
    // worlds skip it too (Java DebugChunkGenerator.buildSurface is a
    // no-op). Preset worlds use their own surfaceDepthNoise + sea level.
    if (!flatWorld && !debugWorld)
    // surfaceDepthNoise sampled at scale 0.0625 like Java
    for (int bz = 0; bz < D; ++bz) {
        for (int bx = 0; bx < W; ++bx) {
            const int wx = originX + bx;
            const int wz = originZ + bz;
            const gen::BiomeDefinition& biome = biomeAtCell(seed, wx, wz);
            const int surfY = Heightmap::getSurface(worldSurface, bx, bz, W);
            if (surfY < minY) continue;

            // surfaceDepthNoise for this column (4-octave at 0.0625 scale)
            const double depthNoise = preset
                ? pts->surfDepth(wx * 0.0625, wz * 0.0625, 0.0625, 0.0625 * bx)
                : surfDepth.sample(wx * 0.0625, wz * 0.0625, 0.0625,
                                   0.0625 * bx);
            // Typical surface builder: fill = (int)(depthNoise/3 + 3 + rand*0.25)
            // We use a fixed 4 layers (simplified) — matches Java's 1 surface + 3 dirt
            const int fillDepth = static_cast<int>(depthNoise / 3.0 + 3.0);
            const int clampedFill = std::max(1, std::min(fillDepth, 5));

            // Java DefaultSurfaceBuilder thresholds: the surface block is
            // topBlock at/above seaLevel-1, underwaterBlock (gravel etc.)
            // only on deep floors below seaLevel-7-fillDepth, and
            // underBlock (dirt) in between. Deep floors get plain stone
            // filler below the single underwater-material layer.
            const int j = clampedFill;
            bool deepFloor = false;
            int layers = 0;
            bool entered = false;
            for (int by = surfY; by >= minY && layers <= j; --by) {
                const std::size_t idx = (static_cast<std::size_t>(by-minY)*D+bz)*W+bx;
                const std::uint16_t cur = blocks[idx];
                if (cur == 0) { entered = false; layers = 0; continue; }
                // Java skips non-stone cells (water, ore veins) without
                // ending the scan — the first stone below still receives
                // the surface material.
                if (static_cast<block::BlockId>(cur) != block::BlockId::STONE)
                    continue;
                if (!entered) { entered = true; layers = 0; }
                if (layers == 0) {
                    if (by >= seaLvl - 1)
                        blocks[idx] = static_cast<std::uint16_t>(biome.surfaceBlock);
                    else if (by < seaLvl - 7 - j) {
                        blocks[idx] = static_cast<std::uint16_t>(biome.underwaterBlock);
                        deepFloor = true;
                    } else
                        blocks[idx] = static_cast<std::uint16_t>(biome.subsurfaceBlock);
                } else {
                    blocks[idx] = static_cast<std::uint16_t>(
                        deepFloor ? block::BlockId::STONE : biome.subsurfaceBlock);
                }
                ++layers;
            }
            // Bedrock at y=0 (minY). Preset worlds already ran Java's
            // buildBedrock (randomized floor/ceiling windows).
            if (!preset)
                blocks[static_cast<std::size_t>(0*D+bz)*W+bx] =
                    static_cast<std::uint16_t>(block::BlockId::BEDROCK);
        }
    }

    profMark("heightmaps+surface", tPhase);

    if (!debugWorld) {

    // ---- Structure starts and pieces ----
    structure::StructureContext structureContext{
        blocks, worldSurface, oceanFloor, originX, originZ, W, D, minY, H, seed, 0,
        [&](int worldX, int worldZ) -> const gen::BiomeDefinition& {
            return biomeAtCell(seed, worldX, worldZ);
        }
    };
    structure::StructureManager::generateStructures(structureContext);
    profMark("structures", tPhase);

    // ---- Vanilla feature pass (Java ChunkGenerator.generateFeatures) ----
    // Runs every biome's configured features per GenerationStep.Feature:
    // lakes (LOCAL_MODIFICATIONS), ores + disks (UNDERGROUND_ORES),
    // infested stone (UNDERGROUND_DECORATION). Replaces the old custom
    // placeOres pass; trees/vegetation still come from the custom passes
    // below until the Feature set covers them.
    {
        VolumeFeatureWorld featureWorld(
            blocks, W, D, minY, H, originX, originZ, seed,
            worldSurface, oceanFloor, seaLvl);
        // Java runs generateFeatures per 16x16 chunk — each chunk seeds
        // its own ChunkRandom, so multi-chunk volumes need one pass per
        // chunk column (single-chunk callers just do one iteration).
        auto floorDiv = [](int v, int d) {
            const int q = v / d;
            return (v % d != 0 && (v < 0) != (d < 0)) ? q - 1 : q;
        };
        const int cx0 = floorDiv(originX, 16);
        const int cz0 = floorDiv(originZ, 16);
        const int cx1 = floorDiv(originX + W - 1, 16);
        const int cz1 = floorDiv(originZ + D - 1, 16);
        for (int cx = cx0; cx <= cx1; ++cx)
            for (int cz = cz0; cz <= cz1; ++cz)
                gen::feature::generateVanillaFeatures(
                    featureWorld, seed, cx, cz);
    }
    profMark("vanilla-features", tPhase);

    // ---- Tree pass ----
    loadTreeIds();
    if (gT.loaded)
        placeTrees(blocks, oceanFloor,
                   originX, originZ, W, D, minY, H, seed, seaLvl);
    profMark("trees", tPhase);

    // ---- Decoration pass (Java DefaultBiomeFeatures: vegetation,
    //      springs, disks). Runs last so plants sit on final terrain. ----
    loadDecorIds();
    gPools.load();
    placeDecorations(blocks, worldSurface, oceanFloor,
                     originX, originZ, W, D, minY, H, seed, seaLvl);
    profMark("decorations", tPhase);

    } // !debugWorld
    profMark("TOTAL", tAll);
}

// ============================================================
// Nether terrain — faithful port of Java's CavesChunkGenerator
// (net.minecraft.world.gen.chunk.CavesChunkGenerator), which
// TheNetherDimension.createChunkGenerator() uses for the Nether.
//
// Java facts this mirrors:
//  - World height is 128 (getMaxY()=127, getSeaLevel()=32).
//  - SurfaceChunkGenerator(world, biomes, 4, 8, 128, config, false)
//    swaps the resolutions -> verticalNoiseResolution=8,
//    horizontalNoiseResolution=4, so noiseSizeX=Z=4, noiseSizeY=16
//    (17 column samples), covering y=0..127.
//  - Density noise: 16+16+8 octave Perlin fields seeded from one
//    ChunkRandom(worldSeed), plus a 4-octave surface-depth field.
//  - NetherSurfaceBuilder dresses netherrack runs near sea level
//    (soul sand / gravel), carves cave tops to air or lava.
//  - buildBedrock: randomized 5-layer windows at y=0..4 and y=123..127.
// ============================================================
namespace {

struct NetherIds {
    std::uint16_t netherrack = 0;
    std::uint16_t soulSand = 0;
    std::uint16_t soulSoil = 0;
    std::uint16_t crimsonNylium = 0;
    std::uint16_t warpedNylium = 0;
    std::uint16_t crimsonStem = 0;
    std::uint16_t warpedStem = 0;
    std::uint16_t netherWartBlock = 0;
    std::uint16_t warpedWartBlock = 0;
    std::uint16_t shroomlight = 0;
    std::uint16_t basalt = 0;
    std::uint16_t blackstone = 0;
    std::uint16_t gravel = 0;
    std::uint16_t glowstone = 0;
    std::uint16_t quartzOre = 0;
    std::uint16_t soulFire = 0;
    NetherIds() {
        netherrack = blockIdOf("minecraft:netherrack");
        soulSand   = blockIdOf("minecraft:soul_sand");
        soulSoil   = blockIdOf("minecraft:soul_soil");
        crimsonNylium = blockIdOf("minecraft:crimson_nylium");
        warpedNylium = blockIdOf("minecraft:warped_nylium");
        crimsonStem = blockIdOf("minecraft:crimson_stem");
        warpedStem = blockIdOf("minecraft:warped_stem");
        netherWartBlock = blockIdOf("minecraft:nether_wart_block");
        warpedWartBlock = blockIdOf("minecraft:warped_wart_block");
        shroomlight = blockIdOf("minecraft:shroomlight");
        basalt = blockIdOf("minecraft:basalt");
        blackstone = blockIdOf("minecraft:blackstone");
        gravel     = blockIdOf("minecraft:gravel");
        glowstone  = blockIdOf("minecraft:glowstone");
        quartzOre  = blockIdOf("minecraft:nether_quartz_ore");
        soulFire   = blockIdOf("minecraft:soul_fire");
        if (!netherrack) netherrack = static_cast<std::uint16_t>(block::BlockId::STONE);
        if (!soulSand)   soulSand   = netherrack;
        if (!soulSoil)   soulSoil   = soulSand;
        if (!crimsonNylium) crimsonNylium = netherrack;
        if (!warpedNylium) warpedNylium = netherrack;
        if (!crimsonStem) crimsonStem = netherrack;
        if (!warpedStem) warpedStem = netherrack;
        if (!netherWartBlock) netherWartBlock = netherrack;
        if (!warpedWartBlock) warpedWartBlock = netherrack;
        if (!shroomlight) shroomlight = glowstone;
        if (!basalt) basalt = netherrack;
        if (!blackstone) blackstone = netherrack;
        if (!gravel)     gravel     = netherrack;
        if (!glowstone)  glowstone  = netherrack;
        if (!quartzOre)  quartzOre  = netherrack;
        if (!soulFire)   soulFire   = 0;
    }
};

const NetherIds& netherIds() {
    static const NetherIds ids;
    return ids;
}

constexpr int kNetherHeight = 128;      // Java: y = 0..127 only
constexpr int kNetherSeaLevel = 32;     // Java CavesChunkGenerator.getSeaLevel()
constexpr int kNetherRoofTop = 127;     // buildBedrock roof window top
constexpr int kNetherRoofSpan = 4;      // window covers top-4 .. top

// CavesChunkGenerator.sampleNoiseColumn constants.
constexpr double kNethD = 684.412;
constexpr double kNethE = 2053.236;
constexpr double kNethF = 8.555150000000001;
constexpr double kNethG = 34.2206;
constexpr int    kNethTopFadeStart = 13;  // method_16409 = getNoiseSizeY()-4 = 17-4
constexpr double kNethTopFadeTarget = -10.0;
constexpr double kNethTopFadeWidth = 3.0;

// Generator noise fields, seeded exactly like SurfaceChunkGenerator's
// constructor: one ChunkRandom(worldSeed) feeding four OPNs in order
// (16, 16, 8, 4 octaves). Rebuilt per chunk like TerrainSamplers.
struct NetherSamplers {
    Random rng;
    Random builderRng;
    OPN fieldA, fieldB, fieldC, surfaceDepth, builderNoise;
    explicit NetherSamplers(std::int64_t seed)
        : rng(seed), builderRng(seed),
          fieldA(rng, 16), fieldB(rng, 16), fieldC(rng, 8),
          surfaceDepth(rng, 4), builderNoise(builderRng, 4) {}
};

// SurfaceChunkGenerator.sampleNoise with the Nether's constants.
static double netherSampleNoise(OPN& A, OPN& B, OPN& C,
                                int x, int y, int z) {
    double h = 0.0, iv = 0.0, j = 0.0;
    double k = 1.0;
    for (int l = 0; l < 16; ++l) {
        const double m = OPN::maintainPrecision(x * kNethD * k);
        const double n = OPN::maintainPrecision(y * kNethE * k);
        const double o = OPN::maintainPrecision(z * kNethD * k);
        const double p = kNethE * k;
        if (auto* octave = A.getOctave(l)) h  += octave->sample(m, n, o, p, y * p) / k;
        if (auto* octave = B.getOctave(l)) iv += octave->sample(m, n, o, p, y * p) / k;
        if (l < 8) {
            if (auto* octave = C.getOctave(l)) j += octave->sample(
                OPN::maintainPrecision(x * kNethF * k),
                OPN::maintainPrecision(y * kNethG * k),
                OPN::maintainPrecision(z * kNethF * k),
                kNethG * k, y * kNethG * k) / k;
        }
        k /= 2.0;
    }
    return clampedLerp(h / 512.0, iv / 512.0, (j / 10.0 + 1.0) / 2.0);
}

// CavesChunkGenerator.buildNoiseFalloff: 17 entries (getNoiseSizeY()=17).
static std::array<double, 17> netherNoiseFalloff() {
    std::array<double, 17> ds{};
    for (int i = 0; i < 17; ++i) {
        ds[i] = std::cos(static_cast<double>(i) * M_PI * 6.0 / 17.0) * 2.0;
        double d = i;
        if (i > 17 / 2) d = 17 - 1 - i;
        if (d < 4.0) {
            d = 4.0 - d;
            ds[i] -= d * d * d * 10.0;
        }
    }
    return ds;
}

// SurfaceChunkGenerator.sampleNoiseColumn for the Nether: fills buf[0..16].
static void netherSampleNoiseColumn(std::array<double, 17>& buf, int x, int z,
                                    NetherSamplers& ts,
                                    const std::array<double, 17>& falloff) {
    for (int n = 0; n < 17; ++n) {
        double o = netherSampleNoise(ts.fieldA, ts.fieldB, ts.fieldC, x, n, z);
        o -= falloff[n];
        if (n > kNethTopFadeStart) {
            o = clampedLerp(o, kNethTopFadeTarget,
                            (n - kNethTopFadeStart) / kNethTopFadeWidth);
        }
        buf[n] = o;
    }
}

} // namespace

std::vector<std::uint8_t> ChunkSerializer::generateNetherBiomeMap(
        std::int64_t seed, int originX, int originZ, int W, int D) {
    std::vector<std::uint8_t> biomes(static_cast<std::size_t>(W) * D);
    for (int z = 0; z < D; ++z) {
        for (int x = 0; x < W; ++x) {
            const int worldX = originX + x;
            const int worldZ = originZ + z;
            biomes[static_cast<std::size_t>(z) * W + x] =
                static_cast<std::uint8_t>(world::gen::netherBiomeIdForCoordinates(
                    seed, worldX, worldZ));
        }
    }
    return biomes;
}

std::vector<std::uint16_t> ChunkSerializer::generateNetherBlockVolume(
        std::int64_t seed,
        int originX, int originZ,
        int W, int D, int minY, int H) {
    const NetherIds& ids = netherIds();
    const std::uint16_t bedrock = static_cast<std::uint16_t>(block::BlockId::BEDROCK);
    const std::uint16_t air = static_cast<std::uint16_t>(block::BlockId::AIR);
    const std::uint16_t netherrack = ids.netherrack;
    const std::uint16_t soulSand = ids.soulSand;
    const std::uint16_t gravel = ids.gravel;
    const std::uint16_t glowstone = ids.glowstone;
    const std::uint16_t quartzOre = ids.quartzOre;
    const std::uint16_t lava = lavaBlockId();

    NetherSamplers ts(seed);
    const auto falloff = netherNoiseFalloff();

    std::vector<std::uint16_t> blocks(static_cast<std::size_t>(W) * D * H, 0u);
    auto IDX = [&](int x, int y, int z) -> std::size_t {
        return (static_cast<std::size_t>(y - minY) * D + z) * W + x;
    };
    const int nBottom = minY;
    const int nTop = std::min(minY + kNetherHeight, minY + H);

    // -- Pass 1: density noise (CavesChunkGenerator.populateNoise) --
    // 5x5 noise columns of 17 samples each; trilinear interpolation to
    // every block. ar>0 -> netherrack, else lava below sea level / air.
    std::array<std::array<std::array<double, 17>, 5>, 5> grid;
    const int nbx = originX / 4;   // chunkX * noiseSizeX(4)
    const int nbz = originZ / 4;
    for (int gz = 0; gz < 5; ++gz)
        for (int gx = 0; gx < 5; ++gx)
            netherSampleNoiseColumn(grid[gx][gz], nbx + gx, nbz + gz, ts, falloff);

    const auto lerp = [](double t, double a, double b) { return a + t * (b - a); };
    for (int z = 0; z < D; ++z) {
        for (int x = 0; x < W; ++x) {
            const int cellX = x >> 2, subX = x & 3;
            const int cellZ = z >> 2, subZ = z & 3;
            const double aj = subX / 4.0, ap = subZ / 4.0;
            const auto& c00 = grid[cellX][cellZ];
            const auto& c10 = grid[cellX + 1][cellZ];
            const auto& c01 = grid[cellX][cellZ + 1];
            const auto& c11 = grid[cellX + 1][cellZ + 1];
            for (int y = nBottom; y < nTop; ++y) {
                const int cellY = y >> 3, subY = y & 7;
                const double ab = subY / 8.0;
                const double ac = lerp(ab, c00[cellY],     c00[cellY + 1]);
                const double ad = lerp(ab, c10[cellY],     c10[cellY + 1]);
                const double ae = lerp(ab, c01[cellY],     c01[cellY + 1]);
                const double af = lerp(ab, c11[cellY],     c11[cellY + 1]);
                const double ak = lerp(aj, ac, ad);
                const double al = lerp(aj, ae, af);
                const double aq = lerp(ap, ak, al);
                double ar = clamp(aq / 200.0, -1.0, 1.0);
                ar = ar / 2.0 - ar * ar * ar / 24.0;
                blocks[IDX(x, y, z)] =
                    ar > 0.0 ? netherrack : (y < kNetherSeaLevel ? lava : air);
            }
        }
    }

    // -- Pass 2: NetherSurfaceBuilder per column --
    // Shares one ChunkRandom across the chunk: seeded by
    // ChunkRandom.setSeed(chunkX, chunkZ) = cx*341873128712 + cz*132897987541.
    auto floorDiv16 = [](int v) { return v >= 0 ? v / 16 : (v - 15) / 16; };
    const int chunkX = floorDiv16(originX);
    const int chunkZ = floorDiv16(originZ);
    const std::int64_t chunkSeed = static_cast<std::int64_t>(
        static_cast<std::uint64_t>(static_cast<std::uint64_t>(chunkX) * 341873128712ULL) +
        static_cast<std::uint64_t>(static_cast<std::uint64_t>(chunkZ) * 132897987541ULL));
    Random chunkRng(chunkSeed);
    constexpr int kSurfN = kNetherSeaLevel + 1;  // n = seaLevel + 1 = 33
    for (int lx = 0; lx < W; ++lx) {           // x outer, z inner (Java order)
        for (int lz = 0; lz < D; ++lz) {
            const int wx = originX + lx, wz = originZ + lz;
            const double depthNoise = ts.surfaceDepth.sample(
                wx * 0.0625, wz * 0.0625, 0.0, 0.0625, lx * 0.0625);
            const bool bl = ts.builderNoise.sample(wx * 0.03125, wz * 0.03125, 0.0)
                            + chunkRng.nextDouble() * 0.2 > 0.0;
            const bool bl2 = ts.builderNoise.sample(wx * 0.03125, 109.0, wz * 0.03125)
                             + chunkRng.nextDouble() * 0.2 > 0.0;
            const int q = static_cast<int>(
                depthNoise / 3.0 + 3.0 + chunkRng.nextDouble() * 0.25);
            int r = -1;
            std::uint16_t b3 = netherrack, b4 = netherrack;
            const auto biome = world::gen::netherBiomeForCoordinates(
                seed, wx, wz);
            if (biome.id == world::gen::NetherBiomeId::SoulSandValley) {
                b3 = ids.soulSoil ? ids.soulSoil : ids.soulSand;
                b4 = ids.soulSoil ? ids.soulSoil : ids.soulSand;
            } else if (biome.id == world::gen::NetherBiomeId::CrimsonForest) {
                b3 = ids.crimsonNylium;
                b4 = ids.netherrack;
            } else if (biome.id == world::gen::NetherBiomeId::WarpedForest) {
                b3 = ids.warpedNylium;
                b4 = ids.netherrack;
            } else if (biome.id == world::gen::NetherBiomeId::BasaltDeltas) {
                b3 = ids.blackstone;
                b4 = ids.basalt;
            }
            for (int s = kNetherHeight - 1; s >= nBottom; --s) {
                if (s >= minY + H) continue;
                std::uint16_t& cell = blocks[IDX(lx, s, lz)];
                if (cell == air) { r = -1; continue; }
                if (cell != netherrack) continue;
                if (r == -1) {
                    if (q <= 0) { b3 = air; b4 = netherrack; }
                    else if (s >= kSurfN - 4 && s <= kSurfN + 1) {
                        b3 = netherrack; b4 = netherrack;
                        if (bl2) { b3 = gravel;     b4 = netherrack; }
                        if (bl)  { b3 = soulSand;   b4 = soulSand; }
                    }
                    if (s < kSurfN && b3 == air) b3 = lava;
                    r = q;
                    cell = (s >= kSurfN - 1) ? b3 : b4;
                    continue;
                }
                if (r <= 0) continue;
                --r;
                cell = b4;
            }
        }
    }

    // -- Pass 2b: Crimson/Warped huge-fungus trees --
    // Java HugeFungusFeature: tall stem, 5/6-block wart hat, and
    // occasional shroomlight in the canopy. We place one on selected
    // nylium columns only, avoiding lava, bedrock, and occupied cells.
    {
        Random fungusRng((seed * 41 + chunkX) * 41 + chunkZ);
        for (int attempt = 0; attempt < 5; ++attempt) {
            const int gx = fungusRng.nextInt(W);
            const int gz = fungusRng.nextInt(D);
            int groundY = nBottom;
            bool foundGround = false;
            for (int y = kNetherHeight - 2; y >= nBottom; --y) {
                if (y < nBottom || y >= nBottom + H) continue;
                const std::uint16_t surface = blocks[IDX(gx, y, gz)];
                if (surface != ids.crimsonNylium && surface != ids.warpedNylium)
                    continue;
                groundY = y;
                foundGround = true;
                break;
            }
            if (!foundGround) continue;

            const bool crimson = blocks[IDX(gx, groundY, gz)] == ids.crimsonNylium;
            const std::uint16_t stem = crimson ? ids.crimsonStem : ids.warpedStem;
            const std::uint16_t hat = crimson ? ids.netherWartBlock : ids.warpedWartBlock;
            const int trunkHeight = 5 + fungusRng.nextInt(4);
            bool blocked = false;
            for (int y = groundY + 1; y <= groundY + trunkHeight + 4; ++y) {
                if (y >= nBottom + H) { blocked = true; break; }
                const std::uint16_t cell = blocks[IDX(gx, y, gz)];
                if (cell == lava || cell == bedrock) { blocked = true; break; }
            }
            if (blocked) continue;

            for (int y = groundY + 1; y <= groundY + trunkHeight; ++y)
                blocks[IDX(gx, y, gz)] = stem;

            const int hatY = groundY + trunkHeight;
            for (int dz = -2; dz <= 2; ++dz) {
                for (int dx = -2; dx <= 2; ++dx) {
                    if (std::abs(dx) + std::abs(dz) > 3) continue;
                    const int px = gx + dx, pz = gz + dz;
                    if (px < 0 || px >= W || pz < 0 || pz >= D) continue;
                    for (int dy = 0; dy <= 1; ++dy) {
                        const int py = hatY + dy;
                        if (py < nBottom || py >= nBottom + H) continue;
                        if (dy == 1 && std::abs(dx) == 2 && std::abs(dz) == 2)
                            continue;
                        if (blocks[IDX(px, py, pz)] == air)
                            blocks[IDX(px, py, pz)] = hat;
                    }
                }
            }
            const int capY = hatY + 2;
            if (capY < nBottom + H)
                blocks[IDX(gx, capY, gz)] = hat;
            if (fungusRng.nextInt(3) == 0 && hatY >= nBottom && hatY < nBottom + H)
                blocks[IDX(gx, hatY, gz)] = ids.shroomlight;
        }
    }

    // -- Pass 3: buildBedrock + world ceiling --
    // Same chunkRandom continues (Java calls buildBedrock right after
    // buildSurface). Column order is z-outer/x-inner (CuboidBlockIterator
    // steps x fastest). Roof window m=127..123, floor m=4..0, each layer
    // kept unless its height exceeds rand(5). y>=128 is filled solid:
    // Java simply has no world above 127.
    for (int lz = 0; lz < D; ++lz) {
        for (int lx = 0; lx < W; ++lx) {
            for (int m = kNetherRoofTop; m >= kNetherRoofTop - kNetherRoofSpan; --m) {
                const int roll = chunkRng.nextInt(5);
                if (m >= minY && m < minY + H && m >= kNetherRoofTop - roll)
                    blocks[IDX(lx, m, lz)] = bedrock;
            }
            for (int m = 4; m >= 0; --m) {
                const int roll = chunkRng.nextInt(5);
                const int y = minY + m;
                if (y < minY + H && m <= roll)
                    blocks[IDX(lx, y, lz)] = bedrock;
            }
            for (int y = kNetherRoofTop + 1; y < minY + H; ++y)
                blocks[IDX(lx, y, lz)] = bedrock;
        }
    }

    // -- Pass 4: decorations (glowstone clusters, quartz ore) --
    Random decorRng((seed * 31 + chunkX) * 31 + chunkZ);
    auto setIfNetherrack = [&](int x, int y, int z, std::uint16_t id) {
        if (x < 0 || x >= W || z < 0 || z >= D || y < minY || y >= minY + H) return;
        if (blocks[IDX(x, y, z)] == netherrack) blocks[IDX(x, y, z)] = id;
    };
    // Glowstone: small blobs embedded in / on netherrack.
    const int glowAttempts = 3 + decorRng.nextInt(4);
    for (int i = 0; i < glowAttempts; ++i) {
        const int gx = decorRng.nextInt(W);
        const int gz = decorRng.nextInt(D);
        const int gy = minY + 8 + decorRng.nextInt(80);
        const int radius = 1 + decorRng.nextInt(2);
        for (int dy = -radius; dy <= radius; ++dy)
            for (int dz = -radius; dz <= radius; ++dz)
                for (int dx = -radius; dx <= radius; ++dx) {
                    if (dx * dx + dy * dy + dz * dz > radius * radius + 1) continue;
                    if (decorRng.nextInt(3) == 0) continue;
                    setIfNetherrack(gx + dx, gy + dy, gz + dz, glowstone);
                }
    }
    // Nether quartz ore veins.
    const int oreAttempts = 4 + decorRng.nextInt(4);
    for (int i = 0; i < oreAttempts; ++i) {
        const int ox = decorRng.nextInt(W);
        const int oz = decorRng.nextInt(D);
        const int oy = minY + 4 + decorRng.nextInt(70);
        const int radius = 1 + decorRng.nextInt(2);
        for (int dy = -radius; dy <= radius; ++dy)
            for (int dz = -radius; dz <= radius; ++dz)
                for (int dx = -radius; dx <= radius; ++dx) {
                    if (dx * dx + dy * dy + dz * dz > radius * radius) continue;
                    setIfNetherrack(ox + dx, oy + dy, oz + dz, quartzOre);
                }
    }

    // -- Soul fire patches (Java DefaultBiomeFeatures.SOUL_FIRE_CONFIG
    //    decorated by HellFireDecorator/CountDecoratorConfig(10) in every
    //    nether biome except crimson_forest): nextInt(nextInt(10)+1)+1
    //    random positions at y = nextInt(120)+4. RandomPatchFeature then
    //    requires an air target with soul_soil directly below (whitelist)
    //    and SoulFireBlock.canPlaceAt (soul base) — satisfied here.
    if (ids.soulFire) {
        const int soulFireCount =
            decorRng.nextInt(decorRng.nextInt(10) + 1) + 1;
        for (int i = 0; i < soulFireCount; ++i) {
            const int fx = decorRng.nextInt(W);
            const int fz = decorRng.nextInt(D);
            const int fy = 4 + decorRng.nextInt(120);
            if (fy < minY || fy >= minY + H || fy - 1 < minY) continue;
            const auto patchBiome = world::gen::netherBiomeForCoordinates(
                seed, originX + fx, originZ + fz);
            if (patchBiome.id ==
                world::gen::NetherBiomeId::CrimsonForest) continue;
            if (blocks[IDX(fx, fy, fz)] != air) continue;
            if (blocks[IDX(fx, fy - 1, fz)] != ids.soulSoil) continue;
            blocks[IDX(fx, fy, fz)] = ids.soulFire;
        }
    }

    // -- Pass 5: nether fortress structures --
    {
        static const std::vector<int> kEmptyHeights;
        static const gen::BiomeDefinition& kNetherBiome =
            gen::BiomeRegistry::fromName("nether");
        structure::StructureContext fortressContext{
            blocks, kEmptyHeights, kEmptyHeights, originX, originZ, W, D,
            minY, H, seed, 1,
            [&](int, int) -> const gen::BiomeDefinition& { return kNetherBiome; }
        };
        structure::NetherFortressGenerator::generate(fortressContext);
        structure::BastionRemnantGenerator::generate(fortressContext);
        structure::NetherFossilGenerator::generate(fortressContext);
        structure::RuinedPortalGenerator::generateNether(fortressContext);
    }

    return blocks;
}

// ============================================================
// End dimension — FloatingIslandsChunkGenerator port
// ============================================================

std::vector<std::uint8_t> ChunkSerializer::generateEndBiomeMap(
        std::int64_t, int, int, int W, int D) {
    // BiomeRegistry id 9 is "the_end". Java's TheEndBiomeSource has five
    // End biomes; the gameplay-visible one for generation is
    // small_end_islands (method_8757 < -20 outside the main island), which
    // the block pass below evaluates directly.
    return std::vector<std::uint8_t>(static_cast<std::size_t>(W) * D, 9);
}

// ============================================================
// The End — FloatingIslandsChunkGenerator (Java 1.15)
//
// Faithful port of:
//   net/minecraft/world/gen/chunk/FloatingIslandsChunkGenerator.java
//   net/minecraft/world/gen/chunk/SurfaceChunkGenerator.java (pipeline)
//   net/minecraft/world/biome/source/TheEndBiomeSource.java (method_8757)
//   net/minecraft/world/gen/feature/EndSpikeFeature.java
//   net/minecraft/world/gen/feature/EndIslandFeature.java + EndIslandDecorator
//
// Parameters (Java): super(world, biomes, 8, 4, 128, config, true)
//   -> verticalNoiseResolution = 4, horizontalNoiseResolution = 8
//   -> noiseSizeX = noiseSizeZ = 2, noiseSizeY = 32 (33 column samples)
//   -> worldHeight = 128: only y < 128 is filled; above stays air.
// Density constants: d=1368.824 e=684.412 f=17.1103 g=4.277575,
// top fade j=-3000 over i=64 cells above cell 14, bottom fade toward
// -30 below cell 8. defaultBlock=end_stone, defaultFluid=air,
// seaLevel=0. computeNoiseRange = {method_8757(x,z), 0} and
// computeNoiseFalloff = 8 - depth, so the End biome "depth" field both
// selects the biome zone and sculpts the islands.
// ============================================================
namespace {

// Java SimplexNoiseSampler (2-D variant) — used by TheEndBiomeSource.
class SimplexNoise2D {
public:
    explicit SimplexNoise2D(Random& random) {
        originX_ = random.nextDouble() * 256.0;
        originY_ = random.nextDouble() * 256.0;
        originZ_ = random.nextDouble() * 256.0;
        for (int i = 0; i < 256; ++i) permutations_[i] = i;
        for (int i = 0; i < 256; ++i) {
            const int j = random.nextInt(256 - i);
            const int k = permutations_[i];
            permutations_[i] = permutations_[j + i];
            permutations_[j + i] = k;
        }
    }

    double sample(double x, double y) const {
        static constexpr double kSqrt3 = 1.7320508075688772;
        static constexpr double kSkew2 = 0.5 * (kSqrt3 - 1.0);
        static constexpr double kUnskew2 = (3.0 - kSqrt3) / 6.0;
        static constexpr int kGrad[16][3] = {
            {1,1,0},{-1,1,0},{1,-1,0},{-1,-1,0},{1,0,1},{-1,0,1},{1,0,-1},{-1,0,-1},
            {0,1,1},{0,-1,1},{0,1,-1},{0,-1,-1},{1,1,0},{0,-1,1},{-1,1,0},{0,-1,-1}};
        const double d = (x + y) * kSkew2;
        const int i = static_cast<int>(std::floor(x + d));
        const double e = static_cast<double>(i +
            static_cast<int>(std::floor(y + d))) * kUnskew2;
        const double f = static_cast<double>(i) - e;
        const int j = static_cast<int>(std::floor(y + d));
        const double g = static_cast<double>(j) - e;
        const double h = x - f;
        int l, m;
        double k, n;
        if (h > (k = y - g)) { l = 1; m = 0; }
        else { l = 0; m = 1; }
        n = h - l + kUnskew2;
        const double o = k - m + kUnskew2;
        const double p = h - 1.0 + 2.0 * kUnskew2;
        const double q = k - 1.0 + 2.0 * kUnskew2;
        const int r = i & 0xFF, s = j & 0xFF;
        const auto gradAt = [&](int hash) { return permutations_[hash & 0xFF]; };
        const int t = gradAt(r + gradAt(s)) % 12;
        const int u = gradAt(r + l + gradAt(s + m)) % 12;
        const int v = gradAt(r + 1 + gradAt(s + 1)) % 12;
        const auto dot = [](const int* g, double gx, double gy, double gz) {
            return static_cast<double>(g[0]) * gx +
                   static_cast<double>(g[1]) * gy +
                   static_cast<double>(g[2]) * gz;
        };
        const auto grad = [&](int hash, double gx, double gy, double gz) {
            double e2 = 0.5 - gx * gx - gy * gy - gz * gz;
            if (e2 < 0.0) return 0.0;
            e2 *= e2;
            return e2 * e2 * dot(kGrad[hash], gx, gy, gz);
        };
        return 70.0 * (grad(t, h, k, 0.0) + grad(u, n, o, 0.0) + grad(v, p, q, 0.0));
    }

private:
    int permutations_[512]{};
    double originX_ = 0, originY_ = 0, originZ_ = 0;
};

// End generator samplers: one ChunkRandom(worldSeed) feeding the three
// density OPNs (16/16/8 octaves) then the 4-octave surface-depth field,
// exactly like SurfaceChunkGenerator's constructor order.
struct EndSamplers {
    Random rng;
    OPN fieldA, fieldB, fieldC, surfaceDepth;
    explicit EndSamplers(std::int64_t seed)
        : rng(seed),
          fieldA(rng, 16), fieldB(rng, 16), fieldC(rng, 8),
          surfaceDepth(rng, 4) {}
};

// SurfaceChunkGenerator.sampleNoise with the End's constants.
constexpr double kEndD = 1368.824;
constexpr double kEndE = 684.412;
constexpr double kEndF = 17.110300000000002;
constexpr double kEndG = 4.277575000000001;

static double endSampleNoise(OPN& A, OPN& B, OPN& C,
                             int x, int y, int z) {
    double h = 0.0, iv = 0.0, j = 0.0;
    double k = 1.0;
    for (int l = 0; l < 16; ++l) {
        const double m = OPN::maintainPrecision(x * kEndD * k);
        const double n = OPN::maintainPrecision(y * kEndE * k);
        const double o = OPN::maintainPrecision(z * kEndD * k);
        const double p = kEndE * k;
        if (auto* octave = A.getOctave(l)) h  += octave->sample(m, n, o, p, y * p) / k;
        if (auto* octave = B.getOctave(l)) iv += octave->sample(m, n, o, p, y * p) / k;
        if (l < 8) {
            if (auto* octave = C.getOctave(l)) j += octave->sample(
                OPN::maintainPrecision(x * kEndF * k),
                OPN::maintainPrecision(y * kEndG * k),
                OPN::maintainPrecision(z * kEndF * k),
                kEndG * k, y * kEndG * k) / k;
        }
        k /= 2.0;
    }
    return clampedLerp(h / 512.0, iv / 512.0, (j / 10.0 + 1.0) / 2.0);
}

static double endMethod8757(const SimplexNoise2D& noise, int i, int j) {
    const int k = i / 2, l = j / 2;
    const int m = i % 2, n = j % 2;
    float f = 100.0f - std::sqrt(static_cast<float>(i * i + j * j)) * 8.0f;
    f = std::clamp(f, -100.0f, 80.0f);
    for (int o = -12; o <= 12; ++o) {
        for (int p = -12; p <= 12; ++p) {
            const long q = k + o, r = l + p;
            // Java: skip cells INSIDE the 64-chunk main-island radius —
            // only outer cells whose noise dips below -0.9 contribute.
            if (q * q + r * r <= 4096L) continue;
            if (!(noise.sample(static_cast<double>(q), static_cast<double>(r)) < -0.9)) continue;
            const float g = std::fmod(
                (std::fabs(static_cast<float>(q)) * 3439.0f +
                 std::fabs(static_cast<float>(r)) * 147.0f), 13.0f) + 9.0f;
            const float h = static_cast<float>(m - o * 2);
            const float s = static_cast<float>(n - p * 2);
            float t = 100.0f - std::sqrt(h * h + s * s) * g;
            t = std::clamp(t, -100.0f, 80.0f);
            f = std::max(f, t);
        }
    }
    return f;
}

// FloatingIslandsChunkGenerator.computeNoiseRange: {method_8757, 0}.
// FloatingIslandsChunkGenerator.computeNoiseFalloff: 8 - depth.
// method_16409 -> (getNoiseSizeY()-4)/2 = (33-4)/2 = 14
// method_16410 -> 8.0
constexpr int    kEndNSX = 2;      // noiseSizeX = 16/8
constexpr int    kEndNSZ = 2;
constexpr int    kEndNSY = 32;     // noiseSizeY = 128/4
constexpr int    kEndColLen = kEndNSY + 1;
constexpr int    kEndHRES = 8;     // horizontalNoiseResolution
constexpr int    kEndVRES = 4;     // verticalNoiseResolution
constexpr double kEndTopFadeStart = 14.0;  // method_16409() / 2
constexpr double kEndTopFadeTarget = -3000.0;
constexpr double kEndTopFadeWidth = 64.0;
constexpr double kEndBotFadeEnd = 8.0;     // method_16410()
constexpr double kEndBotFadeTarget = -30.0;

// sampleNoiseColumn for the End: buf[0..32].
static void endSampleNoiseColumn(std::array<double, kEndColLen>& buf,
                                 int x, int z, EndSamplers& ts,
                                 const SimplexNoise2D& biomeNoise) {
    const double depth = endMethod8757(biomeNoise, x, z);
    for (int n = 0; n < kEndColLen; ++n) {
        double o = endSampleNoise(ts.fieldA, ts.fieldB, ts.fieldC, x, n, z);
        o -= (8.0 - depth);   // computeNoiseFalloff(depth, 0, n) = 8 - depth
        if (static_cast<double>(n) > kEndTopFadeStart) {
            o = clampedLerp(o, kEndTopFadeTarget,
                (static_cast<double>(n) - kEndTopFadeStart) / kEndTopFadeWidth);
        } else if (static_cast<double>(n) < kEndBotFadeEnd) {
            o = clampedLerp(o, kEndBotFadeTarget,
                (kEndBotFadeEnd - static_cast<double>(n)) / (kEndBotFadeEnd - 1.0));
        }
        buf[n] = o;
    }
}

// EndSpikeFeature.SpikeCache.load: deterministic 10-spike ring at radius 42.
struct EndSpike {
    int centerX, centerZ, radius, height;
    bool guarded;
};

static std::vector<EndSpike> endSpikeList(std::int64_t seed) {
    // getSpikes: new Random(seed).nextLong() & 0xFFFF seeds the shuffle.
    Random r(seed);
    Random shuffle(static_cast<int64_t>(r.nextLong() & 0xFFFFL));
    std::array<int, 10> order{0,1,2,3,4,5,6,7,8,9};
    // Collections.shuffle(list, random): Fisher-Yates from the tail.
    for (int i = 9; i > 0; --i) {
        const int j = shuffle.nextInt(i + 1);
        std::swap(order[i], order[j]);
    }
    std::vector<EndSpike> spikes;
    spikes.reserve(10);
    for (int i = 0; i < 10; ++i) {
        const int j = static_cast<int>(std::floor(
            42.0 * std::cos(2.0 * (-M_PI + 0.3141592653589793 * i))));
        const int k = static_cast<int>(std::floor(
            42.0 * std::sin(2.0 * (-M_PI + 0.3141592653589793 * i))));
        const int l = order[i];
        spikes.push_back({j, k, 2 + l / 3, 76 + l * 3, l == 1 || l == 2});
    }
    return spikes;
}

} // namespace

// Topmost solid Y at a world column in the End — port of
// SurfaceChunkGenerator.getHeightOnGround for the floating-islands
// generator (HRES=8, VRES=4, seaLevel=0, defaultBlock=end_stone).
int endSurfaceYImpl(std::int64_t seed, int wx, int wz) {
    auto floorDiv = [](int v, int d) {
        int q = v / d;
        if (v % d < 0) --q;
        return q;
    };
    auto floorMod = [](int v, int d) {
        int r = v % d;
        return r < 0 ? r + d : r;
    };
    Random biomeRng(seed);
    for (int i = 0; i < 17292; ++i) biomeRng.next(1);
    SimplexNoise2D biomeNoise(biomeRng);
    EndSamplers ts(seed);

    const int i = floorDiv(wx, kEndHRES), j = floorDiv(wz, kEndHRES);
    const double d = floorMod(wx, kEndHRES) / static_cast<double>(kEndHRES);
    const double e = floorMod(wz, kEndHRES) / static_cast<double>(kEndHRES);
    std::array<double, kEndColLen> c00{}, c10{}, c01{}, c11{};
    endSampleNoiseColumn(c00, i,     j,     ts, biomeNoise);
    endSampleNoiseColumn(c10, i + 1, j,     ts, biomeNoise);
    endSampleNoiseColumn(c01, i,     j + 1, ts, biomeNoise);
    endSampleNoiseColumn(c11, i + 1, j + 1, ts, biomeNoise);

    // Java MathHelper.lerp3(u, d, e, f, p, h, r, g, q, o, s) is a
    // trilinear over the 8 column-corner samples; expand it explicitly.
    // Corner columns: c00=(i,j) c10=(i+1,j) c01=(i,j+1) c11=(i+1,j+1).
    for (int n = kEndNSY - 1; n >= 0; --n) {
        const double f0 = c00[n], p0 = c00[n + 1];
        const double h0 = c10[n], r0 = c10[n + 1];
        const double g0 = c01[n], q0 = c01[n + 1];
        const double o0 = c11[n], s0 = c11[n + 1];
        for (int t = kEndVRES - 1; t >= 0; --t) {
            const double u = t / static_cast<double>(kEndVRES);
            // x-lerp (d) at each (z,y) corner pair, then z-lerp (e), y-lerp (u)
            const double x00 = f0 + d * (h0 - f0), x01 = p0 + d * (r0 - p0);
            const double x10 = g0 + d * (o0 - g0), x11 = q0 + d * (s0 - q0);
            const double z0  = x00 + e * (x10 - x00);
            const double z1  = x01 + e * (x11 - x01);
            const double v = z0 + u * (z1 - z0);
            const int w = n * kEndVRES + t;
            // Sea level is 0: any positive density is end_stone (solid).
            if (!(v > 0.0) && w >= 0) continue;
            return w + 1;
        }
    }
    return 0;
}

// ============================================================
// End cities (Java EndCityGenerator + EndCityFeature)
//
// Stateless per-chunk port: every chunk re-derives the same spaced
// start chunks (20/11 grid, salt 10387313), validates the island
// height, rebuilds the identical piece graph with a per-start RNG and
// stamps each template — StructureTemplate::placeAnchored clips to the
// volume, so multi-chunk cities assemble across chunk borders.
// ============================================================
namespace {

struct EndCityPiece {
    int x = 0, y = 0, z = 0;
    int rot = 0;    // 0..3 (NONE, CW90, CW180, CCW90)
    bool carve = true; // Java ignoreAir -> write template air
    int length = 0;    // Java StructurePiece.length (createPart group id)
    std::string tpl;
    std::shared_ptr<world::structure::StructureTemplate> tplObj;
    int sx = 0, sy = 0, sz = 0;

    // Java Structure.calculateBoundingBox -> method_27267 with
    // position=ORIGIN and mirror=NONE: the anchor is the template
    // origin, so rotated pieces extend into negative axes.
    void box(int& x0, int& y0, int& z0, int& x1, int& y1, int& z1) const {
        const bool swap = rot == 1 || rot == 3;
        const int k = (swap ? sz : sx) - 1;
        const int l = sy - 1;
        const int m = (swap ? sx : sz) - 1;
        int bx0, by0, bz0, bx1, by1, bz1;
        switch (((rot % 4) + 4) % 4) {
            case 1: bx0 = -k; by0 = 0; bz0 = 0; bx1 = 0; by1 = l; bz1 = m; break;
            case 2: bx0 = -k; by0 = 0; bz0 = -m; bx1 = 0; by1 = l; bz1 = 0; break;
            case 3: bx0 = 0; by0 = 0; bz0 = -m; bx1 = k; by1 = l; bz1 = 0; break;
            default: bx0 = 0; by0 = 0; bz0 = 0; bx1 = k; by1 = l; bz1 = m; break;
        }
        x0 = x + bx0; y0 = y + by0; z0 = z + bz0;
        x1 = x + bx1; y1 = y + by1; z1 = z + bz1;
    }
    bool intersects(const EndCityPiece& o) const {
        int ax0, ay0, az0, ax1, ay1, az1;
        int bx0, by0, bz0, bx1, by1, bz1;
        box(ax0, ay0, az0, ax1, ay1, az1);
        o.box(bx0, by0, bz0, bx1, by1, bz1);
        return ax0 <= bx1 && ax1 >= bx0 && ay0 <= by1 && ay1 >= by0 &&
               az0 <= bz1 && az1 >= bz0;
    }
};

using EndCityMetaFn =
    std::function<void(int, int, int, int, const std::string&)>;

enum class EndCityPart { Building, SmallTower, Bridge, FatTower };

struct EndCityGen {
    world::structure::StructureContext& ctx;
    ::Random& rng;
    bool shipGenerated = false; // Java BRIDGE_PIECE.shipGenerated
    const EndCityMetaFn& meta;

    // Java createPiece: new anchor = last.pos + rotate(relPos,
    // last.rot); the template's own rotation is tplRot. No stamping —
    // pieces are written only after the whole graph is accepted
    // (Java commits children to the start's piece list).
    EndCityPiece makePiece(const EndCityPiece& last,
                           int rx, int ry, int rz, int tplRot,
                           bool carve, const char* tpl);
    static void addPiece(std::vector<EndCityPiece>& out, EndCityPiece p) {
        out.push_back(std::move(p));
    }

    // Java createPart: run the part into a fresh candidate list, then
    // overlap-check every candidate against `out` (first overlapper
    // must share parent.length), stamp nothing yet — accepted pieces
    // are appended to `out` in creation order.
    bool createPart(EndCityPart kind, int depth, const EndCityPiece& parent,
                    int rx, int ry, int rz,
                    std::vector<EndCityPiece>& out);

    bool building(int depth, const EndCityPiece& root,
                  int rx, int ry, int rz, std::vector<EndCityPiece>& out);
    bool smallTower(int depth, const EndCityPiece& root,
                    std::vector<EndCityPiece>& out);
    bool bridge(int depth, const EndCityPiece& root,
                std::vector<EndCityPiece>& out);
    bool fatTower(int depth, const EndCityPiece& root,
                  std::vector<EndCityPiece>& out);
};

EndCityPiece EndCityGen::makePiece(const EndCityPiece& last,
                                   int rx, int ry, int rz, int tplRot,
                                   bool carve, const char* tpl) {
    int ox = rx, oz = rz;
    switch (((last.rot % 4) + 4) % 4) {
        case 1: { const int t = -oz; oz = ox; ox = t; break; }
        case 2: ox = -ox; oz = -oz; break;
        case 3: { const int t = oz; oz = -ox; ox = t; break; }
        default: break;
    }
    EndCityPiece p;
    p.x = last.x + ox;
    p.y = last.y + ry;
    p.z = last.z + oz;
    p.rot = tplRot;
    p.carve = carve;
    p.tpl = tpl;
    p.tplObj = world::structure::TemplateFeature::loadTemplate(
        std::string("end_city/") + tpl + ".nbt");
    if (p.tplObj) {
        p.sx = p.tplObj->sizeX;
        p.sy = p.tplObj->sizeY;
        p.sz = p.tplObj->sizeZ;
    }
    return p;
}

bool EndCityGen::createPart(EndCityPart kind, int depth,
                            const EndCityPiece& parent,
                            int rx, int ry, int rz,
                            std::vector<EndCityPiece>& out) {
    // Java: depth > 8 -> false before the part runs.
    if (depth > 8) return false;
    std::vector<EndCityPiece> list;
    bool ok = false;
    switch (kind) {
        case EndCityPart::Building:
            ok = building(depth, parent, rx, ry, rz, list); break;
        case EndCityPart::SmallTower:
            ok = smallTower(depth, parent, list); break;
        case EndCityPart::Bridge:
            ok = bridge(depth, parent, list); break;
        case EndCityPart::FatTower:
            ok = fatTower(depth, parent, list); break;
    }
    if (!ok) return false;

    // Java: int i = random.nextInt() — one full-range draw per accepted
    // part; every candidate (including nested commits) shares it.
    const int i = static_cast<int>(rng.nextInt());
    for (auto& p : list) {
        p.length = i;
        for (const auto& q : out) {
            if (!p.intersects(q)) continue;
            // Only the FIRST overlapping piece matters (Java
            // getOverlappingPiece); same length as the parent is the
            // "same branch" allowance.
            if (q.length != parent.length) return false;
            break;
        }
    }
    for (auto& p : list) out.push_back(std::move(p));
    return true;
}

bool EndCityGen::building(int depth, const EndCityPiece& root,
                          int rx, int ry, int rz,
                          std::vector<EndCityPiece>& out) {
    // Java BUILDING part. createPart gates depth > 8 already; the
    // part's own check is kept for parity (unreachable in Java too).
    if (depth > 8) return false;
    const int rot = root.rot;
    auto piece = makePiece(root, rx, ry, rz, rot, true, "base_floor");
    addPiece(out, piece);
    const int i = rng.nextInt(3);
    if (i == 0) {
        piece = makePiece(piece, -1, 4, -1, rot, true, "base_roof");
        addPiece(out, piece);
    } else if (i == 1) {
        piece = makePiece(piece, -1, 0, -1, rot, false, "second_floor_2");
        addPiece(out, piece);
        piece = makePiece(piece, -1, 8, -1, rot, false, "second_roof");
        addPiece(out, piece);
        createPart(EndCityPart::SmallTower, depth + 1, piece, 0, 0, 0, out);
    } else if (i == 2) {
        piece = makePiece(piece, -1, 0, -1, rot, false, "second_floor_2");
        addPiece(out, piece);
        piece = makePiece(piece, -1, 4, -1, rot, false, "third_floor_2");
        addPiece(out, piece);
        piece = makePiece(piece, -1, 8, -1, rot, true, "third_roof");
        addPiece(out, piece);
        createPart(EndCityPart::SmallTower, depth + 1, piece, 0, 0, 0, out);
    }
    return true;
}

bool EndCityGen::smallTower(int depth, const EndCityPiece& root,
                            std::vector<EndCityPiece>& out) {
    // Java SMALL_TOWER part.
    const int rot = root.rot;
    auto piece = makePiece(root, 3 + rng.nextInt(2), -3,
                           3 + rng.nextInt(2), rot, true, "tower_base");
    addPiece(out, piece);
    piece = makePiece(piece, 0, 7, 0, rot, true, "tower_piece");
    addPiece(out, piece);
    EndCityPiece mid = piece;
    bool hasMid = rng.nextInt(3) == 0;
    const int i = 1 + rng.nextInt(3);
    for (int j = 0; j < i; ++j) {
        piece = makePiece(piece, 0, 4, 0, rot, true, "tower_piece");
        addPiece(out, piece);
        if (j >= i - 1 || !rng.nextBoolean()) continue;
        mid = piece;
        hasMid = true;
    }
    if (hasMid) {
        // SMALL_TOWER_BRIDGE_ATTACHMENTS (rot, offset).
        static const int kAttach[4][4] = {
            {0, 1, -1, 0}, {1, 6, -1, 1}, {3, 0, -1, 5}, {2, 5, -1, 6}};
        for (const auto& a : kAttach) {
            if (!rng.nextBoolean()) continue;
            const int arot = (rot + a[0]) % 4;
            auto piece3 = makePiece(mid, a[1], a[2], a[3], arot, true,
                                    "bridge_end");
            addPiece(out, piece3);
            createPart(EndCityPart::Bridge, depth + 1, piece3, 0, 0, 0, out);
        }
        piece = makePiece(piece, -1, 4, -1, rot, true, "tower_top");
        addPiece(out, piece);
    } else if (depth == 7) {
        piece = makePiece(piece, -1, 4, -1, rot, true, "tower_top");
        addPiece(out, piece);
    } else {
        return createPart(EndCityPart::FatTower, depth + 1, piece, 0, 0, 0,
                          out);
    }
    return true;
}

bool EndCityGen::bridge(int depth, const EndCityPiece& root,
                        std::vector<EndCityPiece>& out) {
    // Java BRIDGE_PIECE part.
    const int rot = root.rot;
    const int i = rng.nextInt(4) + 1;
    auto piece = makePiece(root, 0, 0, -4, rot, true, "bridge_piece");
    piece.length = -1; // Java marker (overwritten at commit; still read
                       // by nested overlap checks during creation)
    addPiece(out, piece);
    int j = 0;
    for (int k = 0; k < i; ++k) {
        if (rng.nextBoolean()) {
            piece = makePiece(piece, 0, j, -4, rot, true, "bridge_piece");
            addPiece(out, piece);
            j = 0;
            continue;
        }
        if (rng.nextBoolean())
            piece = makePiece(piece, 0, j, -4, rot, true,
                              "bridge_steep_stairs");
        else
            piece = makePiece(piece, 0, j, -8, rot, true,
                              "bridge_gentle_stairs");
        addPiece(out, piece);
        j = 4;
    }
    // Java: ship only when !shipGenerated && nextInt(10-depth)==0 —
    // the nextInt is skipped entirely once a ship exists (short-circuit).
    if (!shipGenerated && rng.nextInt(10 - depth) == 0) {
        piece = makePiece(piece, -8 + rng.nextInt(8), j,
                          -70 + rng.nextInt(10), rot, true, "ship");
        addPiece(out, piece);
        shipGenerated = true;
    } else {
        if (!createPart(EndCityPart::Building, depth + 1, piece,
                        -3, j + 1, -11, out))
            return false;
    }
    piece = makePiece(piece, 4, j, 0, (rot + 2) % 4, true, "bridge_end");
    piece.length = -1;
    addPiece(out, piece);
    return true;
}

bool EndCityGen::fatTower(int depth, const EndCityPiece& root,
                          std::vector<EndCityPiece>& out) {
    // Java FAT_TOWER part.
    const int rot = root.rot;
    auto piece = makePiece(root, -3, 4, -3, rot, true, "fat_tower_base");
    addPiece(out, piece);
    piece = makePiece(piece, 0, 4, 0, rot, true, "fat_tower_middle");
    addPiece(out, piece);
    static const int kAttach[4][4] = {
        {0, 4, -1, 0}, {1, 12, -1, 4}, {3, 0, -1, 8}, {2, 8, -1, 12}};
    for (int i = 0; i < 2 && rng.nextInt(3) != 0; ++i) {
        piece = makePiece(piece, 0, 8, 0, rot, true, "fat_tower_middle");
        addPiece(out, piece);
        for (const auto& a : kAttach) {
            if (!rng.nextBoolean()) continue;
            const int arot = (rot + a[0]) % 4;
            auto piece2 = makePiece(piece, a[1], a[2], a[3], arot, true,
                                    "bridge_end");
            addPiece(out, piece2);
            createPart(EndCityPart::Bridge, depth + 1, piece2, 0, 0, 0, out);
        }
    }
    piece = makePiece(piece, -2, 8, -2, rot, true, "fat_tower_top");
    addPiece(out, piece);
    return true;
}

// Java shouldStartAt biome gate: THE_END main island excluded
// (chunk dist^2 <= 4096), END_HIGHLANDS (f > 40) and END_MIDLANDS
// (f >= 0) pass — END_BARRENS and SMALL_END_ISLANDS reject.
bool endCityBiomeOk(const SimplexNoise2D& biomeNoise, int cx, int cz) {
    if (static_cast<long>(cx) * cx + static_cast<long>(cz) * cz <= 4096L)
        return false;
    return endMethod8757(biomeNoise, cx * 2 + 1, cz * 2 + 1) >= 0.0;
}

// Java getGenerationHeight: rotation from
// new Random(chunkX + chunkZ*10387313) — the sum is 32-bit int
// arithmetic in Java (wraps), then widened to long. Returns the
// min-of-4 heightmap sample; caller applies the >= 60 gate.
int endCityGenerationHeight(std::int64_t seed, int chunkX, int chunkZ) {
    const std::int32_t seed32 = static_cast<std::int32_t>(
        static_cast<std::int64_t>(chunkX) +
        static_cast<std::int64_t>(chunkZ) * 10387313);
    Random hrng(static_cast<std::int64_t>(seed32));
    const int rotIdx = hrng.nextInt(4);
    int i5 = 5, j5 = 5;
    if (rotIdx == 1) i5 = -5;
    else if (rotIdx == 2) { i5 = -5; j5 = -5; }
    else if (rotIdx == 3) j5 = -5;
    const int kx = chunkX * 16 + 7;
    const int kz = chunkZ * 16 + 7;
    return std::min(std::min(
        endSurfaceYImpl(seed, kx, kz),
        endSurfaceYImpl(seed, kx, kz + j5)),
        std::min(
            endSurfaceYImpl(seed, kx + i5, kz),
            endSurfaceYImpl(seed, kx + i5, kz + j5)));
}

void generateEndCities(std::int64_t seed, int originX, int originZ,
                       int W, int D, int minY, int H,
                       std::vector<std::uint16_t>& blocks,
                       const SimplexNoise2D& biomeNoise) {
    static const std::vector<int> kEmptyMaps;
    static gen::BiomeDefinition kEndBiome{};
    world::structure::StructureContext ctx{
        blocks, kEmptyMaps, kEmptyMaps, originX, originZ, W, D, minY, H,
        seed, 2,
        [](int, int) -> const gen::BiomeDefinition& { return kEndBiome; }
    };
    // Java EndCityGenerator.handleMetadata: "Chest" marks the block
    // BELOW the structure block — it gets the end-city treasure loot
    // table. "Elytra" spawns an ItemFrameEntity holding an elytra at the
    // marker cell, facing rotation.rotate(SOUTH). "Sentry" spawns a
    // shulker — also recorded (the server drains both once per tick).
    const EndCityMetaFn meta = [seed](int wx, int wy, int wz, int rot,
                                  const std::string& m) {
        if (m.rfind("Chest", 0) == 0) {
            world::ChestLoot::record(2, wx, wy - 1, wz,
                                     "chests/end_city_treasure", seed);
        } else if (m.rfind("Elytra", 0) == 0) {
            // Java: this.rotation.rotate(Direction.SOUTH) — piece rot
            // {0=NONE,1=CW90,2=CW180,3=CCW90} maps SOUTH to
            // {south,west,north,east} = Direction ids {3,4,2,5}.
            static const int kFacing[4] = {3, 4, 2, 5};
            world::recordStructureEntitySpawn(
                {2, static_cast<double>(wx), static_cast<double>(wy),
                 static_cast<double>(wz), "minecraft:item_frame",
                 kFacing[((rot % 4) + 4) % 4], "minecraft:elytra"});
        } else if (m.rfind("Sentry", 0) == 0) {
            world::recordStructureEntitySpawn(
                {2, static_cast<double>(wx), static_cast<double>(wy),
                 static_cast<double>(wz), "minecraft:shulker", 1, ""});
        }
    };

    world::structure::TemplateFeature::forEachStart(
        ctx, /*spacing*/ 20, /*separation*/ 11, /*seedModifier*/ 10387313,
        /*scanChunks*/ 8,
        // Java shouldStartAt -> biome.hasStructure(END_CITY): only
        // END_HIGHLANDS (f > 40) and END_MIDLANDS (f >= 0) carry the
        // feature. THE_END (main island, chunk dist^2 <= 4096),
        // END_BARRENS (-20 <= f < 0) and SMALL_END_ISLANDS (f < -20)
        // reject it — this is also what keeps cities off the main isle.
        [&](int wx, int wz) {
            return endCityBiomeOk(biomeNoise, wx >> 4, wz >> 4);
        },
        [&](int startWorldX, int startWorldZ) {
            const int chunkX = startWorldX / 16;
            const int chunkZ = startWorldZ / 16;
            const int h = endCityGenerationHeight(seed, chunkX, chunkZ);
            if (h < 60) return;

            // Per-start RNG for the piece graph (Java Start.random).
            ::Random rng = world::structure::TemplateFeature::structureRandom(
                seed, startWorldX, startWorldZ, 0xEC17);
            const int cityRot = rng.nextInt(4);

            EndCityGen gen{ctx, rng, false, meta};
            // Java addPieces: the four root pieces are committed
            // directly (length 0), then ONE top-level createPart builds
            // the whole city subtree — overlap-rejected as a unit.
            // Java: new BlockPos(x*16+8, i, z*16+8) — the template
            // anchor sits at the chunk centre.
            std::vector<EndCityPiece> pieces;
            EndCityPiece base;
            base.x = startWorldX + 8;
            base.y = h;
            base.z = startWorldZ + 8;
            base.rot = cityRot;
            base.carve = true;
            base.tpl = "base_floor";
            base.tplObj = world::structure::TemplateFeature::loadTemplate(
                "end_city/base_floor.nbt");
            if (base.tplObj) {
                base.sx = base.tplObj->sizeX;
                base.sy = base.tplObj->sizeY;
                base.sz = base.tplObj->sizeZ;
            }
            EndCityGen::addPiece(pieces, base);
            auto p = gen.makePiece(pieces.back(), -1, 0, -1, cityRot,
                                   false, "second_floor_1");
            EndCityGen::addPiece(pieces, p);
            p = gen.makePiece(p, -1, 4, -1, cityRot, false,
                              "third_floor_1");
            EndCityGen::addPiece(pieces, p);
            p = gen.makePiece(p, -1, 8, -1, cityRot, true, "third_roof");
            EndCityGen::addPiece(pieces, p);
            gen.createPart(EndCityPart::SmallTower, 1, pieces.back(),
                           0, 0, 0, pieces);
            // Java writes pieces in children order; stamping is clipped
            // per chunk so multi-chunk cities assemble identically.
            for (const auto& piece : pieces) {
                if (piece.tplObj)
                    piece.tplObj->placeAnchored(ctx, piece.x, piece.y,
                                                piece.z, piece.rot, 0,
                                                piece.carve, meta);
            }
            // fn re-runs for every chunk the city overlaps; log once,
            // from the start chunk's own volume.
            if (chunkX == (ctx.originX >> 4) && chunkZ == (ctx.originZ >> 4))
                ::util::Logger::info("World",
                    "End city generated at chunk " +
                    std::to_string(chunkX) + "," + std::to_string(chunkZ) +
                    " (blocks " + std::to_string(startWorldX) + "," +
                    std::to_string(startWorldZ) + ", surface y=" +
                    std::to_string(h) + ")");
        },
        // Java EndCityFeature.getStart averages two nextInt draws per
        // axis for the in-region offset (triangular, not uniform).
        /*averagePairs*/ true);
}

} // namespace

std::vector<std::uint16_t> ChunkSerializer::generateEndBlockVolume(
        std::int64_t seed,
        int originX, int originZ,
        int W, int D, int minY, int H) {
    const std::uint16_t air = static_cast<std::uint16_t>(block::BlockId::AIR);
    const std::uint16_t endStone = static_cast<std::uint16_t>(block::BlockId::END_STONE);
    const std::uint16_t obsidian = static_cast<std::uint16_t>(block::BlockId::OBSIDIAN);
    const std::uint16_t bedrock = static_cast<std::uint16_t>(block::BlockId::BEDROCK);
    const std::uint16_t ironBars = blockIdOf("minecraft:iron_bars");

    std::vector<std::uint16_t> blocks(static_cast<std::size_t>(W) * D * H, air);
    auto IDX = [&](int x, int y, int z) -> std::size_t {
        return (static_cast<std::size_t>(y - minY) * D + z) * W + x;
    };
    auto set = [&](int wx, int wy, int wz, std::uint16_t id) {
        const int lx = wx - originX, lz = wz - originZ;
        if (lx < 0 || lx >= W || lz < 0 || lz >= D) return;
        if (wy < minY || wy >= minY + H) return;
        blocks[IDX(lx, wy, lz)] = id;
    };

    // TheEndBiomeSource: ChunkRandom(seed).consume(17292) -> SimplexNoiseSampler.
    Random biomeRng(seed);
    for (int i = 0; i < 17292; ++i) biomeRng.next(1);
    SimplexNoise2D biomeNoise(biomeRng);

    // ---- Pass 1: density noise (SurfaceChunkGenerator.populateNoise) ----
    // 3x3 noise columns of 33 samples; trilinear to every block for y<128.
    EndSamplers ts(seed);
    const int nCX = W / kEndHRES + 1;
    const int nCZ = D / kEndHRES + 1;
    std::vector<double> noiseGrid(
        static_cast<std::size_t>(nCX) * nCZ * kEndColLen);
    auto NI = [&](int cx, int cz, int cy) -> std::size_t {
        return (static_cast<std::size_t>(cx) * nCZ + cz) * kEndColLen + cy;
    };
    const int genTop = std::min(128, H);   // worldHeight param = 128
    for (int cx = 0; cx < nCX; ++cx) {
        for (int cz = 0; cz < nCZ; ++cz) {
            std::array<double, kEndColLen> col{};
            endSampleNoiseColumn(col, originX / kEndHRES + cx,
                                 originZ / kEndHRES + cz, ts, biomeNoise);
            for (int cy = 0; cy < kEndColLen; ++cy)
                noiseGrid[NI(cx, cz, cy)] = col[cy];
        }
    }

    const auto lerp = [](double t, double a, double b) { return a + t * (b - a); };
    for (int cz = 0; cz + 1 < nCZ; ++cz) {
        for (int cx = 0; cx + 1 < nCX; ++cx) {
            for (int cy = 0; cy < kEndNSY; ++cy) {
                const double d000 = noiseGrid[NI(cx,   cz,   cy  )];
                const double d100 = noiseGrid[NI(cx+1, cz,   cy  )];
                const double d010 = noiseGrid[NI(cx,   cz+1, cy  )];
                const double d110 = noiseGrid[NI(cx+1, cz+1, cy  )];
                const double d001 = noiseGrid[NI(cx,   cz,   cy+1)];
                const double d101 = noiseGrid[NI(cx+1, cz,   cy+1)];
                const double d011 = noiseGrid[NI(cx,   cz+1, cy+1)];
                const double d111 = noiseGrid[NI(cx+1, cz+1, cy+1)];
                const int yBase = cy * kEndVRES;
                if (yBase >= genTop) continue;
                for (int dy = kEndVRES - 1; dy >= 0; --dy) {
                    const int by = yBase + dy;
                    if (by >= genTop || by < minY || by >= minY + H) continue;
                    const double ty = dy / static_cast<double>(kEndVRES);
                    for (int dx = 0; dx < kEndHRES; ++dx) {
                        const int bx = cx * kEndHRES + dx;
                        if (bx >= W) break;
                        const double tx = dx / static_cast<double>(kEndHRES);
                        for (int dz = 0; dz < kEndHRES; ++dz) {
                            const int bz = cz * kEndHRES + dz;
                            if (bz >= D) break;
                            const double tz = dz / static_cast<double>(kEndHRES);
                            const double aq =
                                d000*(1-tx)*(1-ty)*(1-tz) +
                                d100*  tx  *(1-ty)*(1-tz) +
                                d010*(1-tx)*(1-ty)*  tz   +
                                d110*  tx  *(1-ty)*  tz   +
                                d001*(1-tx)*  ty  *(1-tz) +
                                d101*  tx  *  ty  *(1-tz) +
                                d011*(1-tx)*  ty  *  tz   +
                                d111*  tx  *  ty  *  tz;
                            double ar = clamp(aq / 200.0, -1.0, 1.0);
                            ar = ar / 2.0 - ar * ar * ar / 24.0;
                            // seaLevel = 0 and defaultFluid = air -> air below.
                            blocks[IDX(bx, by, bz)] =
                                ar > 0.0 ? endStone : air;
                        }
                    }
                }
            }
        }
    }

    // ---- Pass 2: EndSpikeFeature — obsidian pillars on the r=42 ring ----
    const int chunkX = originX >> 4, chunkZ = originZ >> 4;
    const auto spikes = endSpikeList(seed);
    const auto barsId = [&](bool n, bool e, bool s, bool w) -> std::uint16_t {
        if (!ironBars) return air;
        return static_cast<std::uint16_t>(block::Blocks::stateId(
            "minecraft:iron_bars",
            {{"north", n ? "true" : "false"}, {"east", e ? "true" : "false"},
             {"south", s ? "true" : "false"}, {"west", w ? "true" : "false"}}));
    };
    for (const EndSpike& spike : spikes) {
        // Java generates a spike during the pass of the chunk holding its
        // CENTER, but the pillar writes spill into neighbor chunks — so a
        // chunk must emit every spike whose iterate box
        // [cx+-r, 0..h+10, cz+-r] intersects its own block range.
        if (spike.centerX + spike.radius < originX ||
            spike.centerX - spike.radius >= originX + W ||
            spike.centerZ + spike.radius < originZ ||
            spike.centerZ - spike.radius >= originZ + D)
            continue;
        const int i = spike.radius;
        // Pillar cylinder + air cleared above y=65 (Java generateSpike).
        for (int bz = spike.centerZ - i; bz <= spike.centerZ + i; ++bz) {
            for (int bx = spike.centerX - i; bx <= spike.centerX + i; ++bx) {
                const double dx = bx - spike.centerX;
                const double dz = bz - spike.centerZ;
                // Java isWithinDistance(pos, r): STRICT sqDist < r*r.
                const bool inside = dx * dx + dz * dz <
                    static_cast<double>(i) * i;
                for (int by = 0; by <= spike.height + 10; ++by) {
                    if (inside && by < spike.height) {
                        set(bx, by, bz, obsidian);
                    } else if (by > 65) {
                        set(bx, by, bz, air);
                    }
                }
            }
        }
        if (spike.guarded && ironBars) {
            // Iron-bar cage at height..height+3 (Java guarded pillar).
            for (int m = -2; m <= 2; ++m) {
                for (int n = -2; n <= 2; ++n) {
                    for (int o = 0; o <= 3; ++o) {
                        const bool bEdge = std::abs(m) == 2;
                        const bool bEdge2 = std::abs(n) == 2;
                        const bool bTop = o == 3;
                        if (!bEdge && !bEdge2 && !bTop) continue;
                        const bool bH = m == -2 || m == 2 || bTop;
                        const bool bV = n == -2 || n == 2 || bTop;
                        // Java: NORTH/SOUTH gate on bH && n!=-2 / n!=2;
                        // WEST/EAST gate on bV && m!=-2 / m!=2.
                        set(spike.centerX + m, spike.height + o, spike.centerZ + n,
                            barsId(bH && n != -2, bV && m != 2,
                                   bH && n != 2,  bV && m != -2));
                    }
                }
            }
        }
        // Bedrock cap where the crystal would sit.
        set(spike.centerX, spike.height, spike.centerZ, bedrock);
    }

    // ---- Pass 3: EndIslandDecorator + EndIslandFeature ----
    // Only the small_end_islands biome zone (method_8757 < -20) outside
    // the main island (chunk radius^2 > 4096) receives island features.
    // Island discs reach ~7 blocks past their chunk, so every chunk must
    // evaluate the decoration of its 3x3 neighborhood — Java writes the
    // spill into neighbor chunks during the decorating chunk's feature
    // pass; set() clips each chunk's volume to its own cells.
    auto decorateEndChunk = [&](int dcx, int dcz) {
        const int bi = dcx, bj = dcz;
        const bool mainZone = bi * bi + bj * bj <= 4096L;
        const double f8757 = endMethod8757(biomeNoise,
                                           static_cast<int>(bi * 2 + 1),
                                           static_cast<int>(bj * 2 + 1));
        if (mainZone || f8757 >= -20.0) return;
        const int dOx = dcx * 16, dOz = dcz * 16;
        // Java ChunkGenerator.generateFeatures ->
        // Biome.generateFeatureStep -> DecoratedFeature ->
        // EndIslandDecorator.getPositions -> EndIslandFeature.generate.
        // Seed chain (ChunkRandom):
        //   setSeed(worldSeed, x=chunkX*16, z=chunkZ*16):
        //     seed=worldSeed; l=nextLong()|1; m=nextLong()|1;
        //     n = x*l + z*m ^ worldSeed; setSeed(n); return n.
        //   setFeatureSeed(n, index=0, RAW_GENERATION ordinal=0):
        //     setSeed(n + 0 + 0) — identical state, so the ChunkRandom
        //     below IS the decorator's random.
        Random cr(seed);
        const std::int64_t l1 = cr.nextLong() | 1LL;
        const std::int64_t l2 = cr.nextLong() | 1LL;
        const std::int64_t n =
            (static_cast<std::int64_t>(dOx) * l1 +
             static_cast<std::int64_t>(dOz) * l2) ^ seed;
        cr.setSeed(n);
        // EndIslandDecorator.getPositions: positions are computed
        // eagerly (Stream.of args), THEN each EndIslandFeature
        // generates — do not interleave the two RNG streams.
        if (cr.nextInt(14) != 0) return;
        std::array<std::array<int, 3>, 2> positions{};
        int count = 0;
        positions[count++] = {
            dOx + cr.nextInt(16),
            55 + cr.nextInt(16),
            dOz + cr.nextInt(16)};
        if (cr.nextInt(4) == 0) {
            positions[count++] = {
                dOx + cr.nextInt(16),
                55 + cr.nextInt(16),
                dOz + cr.nextInt(16)};
        }
        for (int t = 0; t < count; ++t) {
            const int px = positions[t][0];
            const int py = positions[t][1];
            const int pz = positions[t][2];
            // EndIslandFeature.generate: layered shrinking discs.
            float fr = static_cast<float>(cr.nextInt(3) + 4);
            int layer = 0;
            while (fr > 0.5f) {
                const int lo = static_cast<int>(std::floor(-fr));
                const int hi = static_cast<int>(std::ceil(fr));
                const float lim = (fr + 1.0f) * (fr + 1.0f);
                for (int j = lo; j <= hi; ++j)
                    for (int k = lo; k <= hi; ++k)
                        if (static_cast<float>(j * j + k * k) <= lim)
                            set(px + j, py + layer, pz + k, endStone);
                fr -= static_cast<float>(cr.nextInt(2)) + 0.5f;
                --layer;
            }
        }
    };
    for (int oz = -1; oz <= 1; ++oz)
        for (int ox = -1; ox <= 1; ++ox)
            decorateEndChunk(chunkX + ox, chunkZ + oz);

    // No buildBedrock pass: Java's FloatingIslandsChunkGeneratorConfig
    // inherits ChunkGeneratorConfig.getMaxY()=0 / getMinY()=256, so
    // SurfaceChunkGenerator.buildBedrock skips both windows — the End has
    // no bedrock floor or ceiling, only void.

    // ---- EndCityFeature pass (Java StructureFeature.END_CITY) ----
    // Runs after terrain, spikes and island discs so the height check
    // sees the final surface. Pieces clip to this chunk's volume;
    // neighbouring chunks stamp the rest of each city.
    generateEndCities(seed, originX, originZ, W, D, minY, H, blocks,
                      biomeNoise);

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
                      seed, ts.depthSampler);
    sampleNoiseColumn(c10, cx+1, cz,   ts.noiseA, ts.noiseB, ts.noiseC,
                      seed, ts.depthSampler);
    sampleNoiseColumn(c01, cx,   cz+1, ts.noiseA, ts.noiseB, ts.noiseC,
                      seed, ts.depthSampler);
    sampleNoiseColumn(c11, cx+1, cz+1, ts.noiseA, ts.noiseB, ts.noiseC,
                      seed, ts.depthSampler);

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

// Same contract as surfaceYImpl but for the NoiseConfig presets
// (single-biome surface/caves/floating_islands): trilinear over the
// preset noise grid, topmost density>0 block, world Y in [0,height).
int surfaceYImplPreset(std::int64_t seed, int wx, int wz,
                       const SurfacePreset& P, const ResolvedSurfacePreset& R) {
    auto floorDiv = [](int v, int d) {
        int q = v / d;
        if (v % d < 0) --q;
        return q;
    };
    SurfaceNoiseSamplers ts(seed, P.simplexSurface);
    const int cx = floorDiv(wx, R.horizRes);
    const int cz = floorDiv(wz, R.horizRes);

    std::vector<double> c00(R.noiseSizeY + 1), c10(R.noiseSizeY + 1),
                            c01(R.noiseSizeY + 1), c11(R.noiseSizeY + 1);
    presetSampleNoiseColumn(c00.data(), cx,   cz,   R, ts, seed);
    presetSampleNoiseColumn(c10.data(), cx+1, cz,   R, ts, seed);
    presetSampleNoiseColumn(c01.data(), cx,   cz+1, R, ts, seed);
    presetSampleNoiseColumn(c11.data(), cx+1, cz+1, R, ts, seed);

    const double tx = static_cast<double>(wx - cx * R.horizRes) / R.horizRes;
    const double tz = static_cast<double>(wz - cz * R.horizRes) / R.horizRes;

    for (int wy = P.height - 1; wy >= 0; --wy) {
        const int cy = wy / R.vertRes;
        const double ty = static_cast<double>(wy - cy * R.vertRes) / R.vertRes;
        if (presetDensityAt(c00.data(), c10.data(), c01.data(), c11.data(),
                            tx, ty, tz, cy) > 0.0)
            return wy;
    }
    return -1;
}

int cachedSurfaceY(std::int64_t seed, int wx, int wz) {
    // Flat worlds: every column tops out at the layer stack (Java
    // heightmap on a FixedBiomeSource/FlatChunkGenerator column).
    const int flatTop = flatColumnTopY();
    if (flatTop != -2) return flatTop;
    // NoiseConfig-preset worlds sample the same pipeline the chunk
    // volume used (cached per thread like the legacy path).
    if (const SurfacePreset* sp = surfacePresetForType(
            world::activeWorldGenSettings().type)) {
        const ResolvedSurfacePreset R = resolveSurfacePreset(*sp);
        static thread_local std::unordered_map<std::uint64_t, int> presetCache;
        static thread_local const SurfacePreset* presetCacheTag = nullptr;
        if (presetCacheTag != sp) { presetCache.clear(); presetCacheTag = sp; }
        const std::uint64_t key =
            static_cast<std::uint64_t>(seed) * 0x9E3779B97F4A7C15ULL
            ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(wx)) << 32)
            ^ static_cast<std::uint64_t>(static_cast<std::uint32_t>(wz));
        if (auto it = presetCache.find(key); it != presetCache.end())
            return it->second;
        if (presetCache.size() > 16384) presetCache.clear();
        const int result = surfaceYImplPreset(seed, wx, wz, *sp, R);
        presetCache.emplace(key, result);
        return result;
    }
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
    std::array<std::int16_t, 256> mbnl; // MOTION_BLOCKING_NO_LEAVES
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
    s.mbnl.fill(-1);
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
                {
                    // MOTION_BLOCKING_NO_LEAVES: solid or fluid, not leaves.
                    const auto& def = block::Blocks::fromRawId(id);
                    if ((def.solid || def.fluid) && s.mbnl[ci] < 0 &&
                        def.name.find("_leaves") == std::string::npos)
                        s.mbnl[ci] = static_cast<std::int16_t>(wy);
                }
                if (s.nonAir[ci] >= 0 && s.solid[ci] >= 0 && s.mbnl[ci] >= 0)
                    break;
            }
        }
    }
    cache[chunkSurfaceKey(seed, cx, cz)] = s;
}

int postCarveSurfaceY(std::int64_t seed, int wx, int wz, bool solid) {
    // Flat worlds never carve — the layer stack is the post-carve surface.
    const int flatTop = flatColumnTopY();
    if (flatTop != -2) return flatTop;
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

int postCarveMbnlY(std::int64_t seed, int wx, int wz) {
    const int flatTop = flatColumnTopY();
    if (flatTop != -2) return flatTop;
    auto floorDiv = [](int v, int d) {
        int q = v / d;
        if (v % d < 0) --q;
        return q;
    };
    const int cx = floorDiv(wx, 16), cz = floorDiv(wz, 16);
    const auto it = postCarveSurfaceCache().find(chunkSurfaceKey(seed, cx, cz));
    if (it == postCarveSurfaceCache().end()) {
        return cachedSurfaceY(seed, wx, wz);
    }
    const std::size_t ci = static_cast<std::size_t>(wz - cz * 16) * 16 + (wx - cx * 16);
    const std::int16_t y = it->second.mbnl[ci];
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

int ChunkSerializer::motionBlockingNoLeavesY(std::int64_t worldSeed,
                                             int worldX, int worldZ) {
    return postCarveMbnlY(worldSeed, worldX, worldZ);
}

int ChunkSerializer::endSurfaceY(std::int64_t seed, int wx, int wz) {
    return endSurfaceYImpl(seed, wx, wz);
}

std::vector<ChunkSerializer::EndSpikeInfo> ChunkSerializer::endSpikes(
        std::int64_t seed) {
    std::vector<EndSpikeInfo> out;
    for (const auto& s : endSpikeList(seed))
        out.push_back({s.centerX, s.centerZ, s.radius, s.height, s.guarded});
    return out;
}

bool ChunkSerializer::endCityStartChunkValid(std::int64_t seed,
                                             int chunkX, int chunkZ) {
    Random biomeRng(seed);
    for (int i = 0; i < 17292; ++i) biomeRng.next(1);
    SimplexNoise2D biomeNoise(biomeRng);
    return endCityBiomeOk(biomeNoise, chunkX, chunkZ) &&
           endCityGenerationHeight(seed, chunkX, chunkZ) >= 60;
}

} // namespace world
