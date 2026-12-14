#include "world/gen/BiomeLayers.h"

#include "world/gen/layer/LayersInternal.h"
#include "world/gen/layer/type/MergingLayer.h"
#include "world/gen/layer/type/ParentedLayer.h"
#include "world/gen/layer/util/CachingLayerContext.h"

#include <cmath>
#include <memory>
#include <mutex>
#include <unordered_map>

namespace world::gen {

namespace util = world::gen::layer::util;
namespace type = world::gen::layer::type;

namespace {

// ============================================================
// AddHillsLayer (MergingLayer + NorthWestCoordinateTransformer)
// transformX/Z subtract 1, so center = sampler(x, z) and the four
// neighbor lookups land on (x,z-1), (x+1,z), (x-1,z), (x,z+1).
// ============================================================
util::LayerFactory addHillsImpl(std::int64_t seed, std::int64_t salt,
                                util::LayerFactory land,
                                util::LayerFactory hills) {
    constexpr int BIRCH_FOREST_ID = 27;
    constexpr int BIRCH_FOREST_HILLS_ID = 28;
    constexpr int DESERT_ID = 2;
    constexpr int DESERT_HILLS_ID = 17;
    constexpr int MOUNTAINS_ID = 3;
    constexpr int WOODED_MOUNTAINS_ID = 34;
    constexpr int FOREST_ID = 4;
    constexpr int WOODED_HILLS_ID = 18;
    constexpr int SNOWY_TUNDRA_ID = 12;
    constexpr int SNOWY_MOUNTAINS_ID = 13;
    constexpr int JUNGLE_ID = 21;
    constexpr int JUNGLE_HILLS_ID = 22;
    constexpr int BAMBOO_JUNGLE_ID = 168;
    constexpr int BAMBOO_JUNGLE_HILLS_ID = 169;
    constexpr int BADLANDS_ID = 37;
    constexpr int WOODED_BADLANDS_PLATEAU_ID = 38;
    constexpr int PLAINS_ID = 1;
    constexpr int GIANT_TREE_TAIGA_ID = 32;
    constexpr int GIANT_TREE_TAIGA_HILLS_ID = 33;
    constexpr int DARK_FOREST_ID = 29;
    constexpr int SAVANNA_ID = 35;
    constexpr int SAVANNA_PLATEAU_ID = 36;
    constexpr int TAIGA_ID = 5;
    constexpr int SNOWY_TAIGA_ID = 30;
    constexpr int SNOWY_TAIGA_HILLS_ID = 31;
    constexpr int TAIGA_HILLS_ID = 19;

    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::mergingLayer(ctx,
        [](util::LayerRandomnessSource& context, util::Sampler& sampler1,
           util::Sampler& sampler2, int x, int z) {
            const int i = sampler1(x, z);
            const int j = sampler2(x, z);
            const int k = (j - 2) % 29;
            const bool skip = layer::isShallowOcean(i) || j < 2 || k != 1 ||
                              (layer::biomeParentId(i) >= 0);
            if (!skip) {
                const int parent = layer::modifiedParentId(i);
                return parent >= 0 ? parent : i;
            }
            if (context.nextInt(3) == 0 || k == 0) {
                int l = i;
                if (i == DESERT_ID) l = DESERT_HILLS_ID;
                else if (i == FOREST_ID) l = WOODED_HILLS_ID;
                else if (i == BIRCH_FOREST_ID) l = BIRCH_FOREST_HILLS_ID;
                else if (i == DARK_FOREST_ID) l = PLAINS_ID;
                else if (i == TAIGA_ID) l = TAIGA_HILLS_ID;
                else if (i == GIANT_TREE_TAIGA_ID) l = GIANT_TREE_TAIGA_HILLS_ID;
                else if (i == SNOWY_TAIGA_ID) l = SNOWY_TAIGA_HILLS_ID;
                else if (i == PLAINS_ID)
                    l = context.nextInt(3) == 0 ? WOODED_HILLS_ID : FOREST_ID;
                else if (i == SNOWY_TUNDRA_ID) l = SNOWY_MOUNTAINS_ID;
                else if (i == JUNGLE_ID) l = JUNGLE_HILLS_ID;
                else if (i == BAMBOO_JUNGLE_ID) l = BAMBOO_JUNGLE_HILLS_ID;
                else if (i == layer::OCEAN_ID) l = layer::DEEP_OCEAN_ID;
                else if (i == layer::LUKEWARM_OCEAN_ID)
                    l = layer::DEEP_LUKEWARM_OCEAN_ID;
                else if (i == layer::COLD_OCEAN_ID) l = layer::DEEP_COLD_OCEAN_ID;
                else if (i == layer::FROZEN_OCEAN_ID)
                    l = layer::DEEP_FROZEN_OCEAN_ID;
                else if (i == MOUNTAINS_ID) l = WOODED_MOUNTAINS_ID;
                else if (i == SAVANNA_ID) l = SAVANNA_PLATEAU_ID;
                else if (layer::areSimilar(i, WOODED_BADLANDS_PLATEAU_ID))
                    l = BADLANDS_ID;
                else if ((i == layer::DEEP_OCEAN_ID ||
                          i == layer::DEEP_LUKEWARM_OCEAN_ID ||
                          i == layer::DEEP_COLD_OCEAN_ID ||
                          i == layer::DEEP_FROZEN_OCEAN_ID) &&
                         context.nextInt(3) == 0) {
                    l = context.nextInt(2) == 0 ? PLAINS_ID : FOREST_ID;
                }
                if (k == 0 && l != i) {
                    const int mod = layer::modifiedParentId(l);
                    l = mod >= 0 ? mod : i;
                }
                if (l != i) {
                    int m = 0;
                    if (layer::areSimilar(sampler1(x, z - 1), i)) ++m;
                    if (layer::areSimilar(sampler1(x + 1, z), i)) ++m;
                    if (layer::areSimilar(sampler1(x - 1, z), i)) ++m;
                    if (layer::areSimilar(sampler1(x, z + 1), i)) ++m;
                    if (m >= 3) return l;
                }
            }
            return i;
        }, std::move(land), std::move(hills));
}

// ============================================================
// CellScaleLayer (ParentedLayer) — transformX/Z: x >> 2, voronoi
// cell scaling with jittered cell centers.
// ============================================================
util::LayerFactory cellScaleImpl(std::int64_t seed, std::int64_t salt,
                                 util::LayerFactory parent) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::parentedLayer(ctx,
        [](util::LayerSampleContext& context, util::Sampler& parent,
           int x, int z) {
            const int i = x - 2;
            const int jj = z - 2;
            const int k = i >> 2;
            const int l = jj >> 2;
            const int m = k << 2;
            const int n = l << 2;
            context.initSeed(m, n);
            const double d = ((static_cast<double>(context.nextInt(1024)) /
                               1024.0) -
                              0.5) *
                                 3.6;
            const double e = ((static_cast<double>(context.nextInt(1024)) /
                               1024.0) -
                              0.5) *
                                 3.6;
            context.initSeed(m + 4, n);
            const double f = ((static_cast<double>(context.nextInt(1024)) /
                               1024.0) -
                              0.5) *
                                 3.6 +
                             4.0;
            const double g = ((static_cast<double>(context.nextInt(1024)) /
                               1024.0) -
                              0.5) *
                                 3.6;
            context.initSeed(m, n + 4);
            const double h = ((static_cast<double>(context.nextInt(1024)) /
                               1024.0) -
                              0.5) *
                                 3.6;
            const double o = ((static_cast<double>(context.nextInt(1024)) /
                               1024.0) -
                              0.5) *
                                 3.6 +
                             4.0;
            context.initSeed(m + 4, n + 4);
            const double p = ((static_cast<double>(context.nextInt(1024)) /
                               1024.0) -
                              0.5) *
                                 3.6 +
                             4.0;
            const double q = ((static_cast<double>(context.nextInt(1024)) /
                               1024.0) -
                              0.5) *
                                 3.6 +
                             4.0;
            const int r = i & 3;
            const int s = jj & 3;
            const double t = ((s - e) * (s - e)) + ((r - d) * (r - d));
            const double u = ((s - g) * (s - g)) + ((r - f) * (r - f));
            const double v = ((s - o) * (s - o)) + ((r - h) * (r - h));
            const double w = ((s - q) * (s - q)) + ((r - p) * (r - p));
            if (t < u && t < v && t < w) {
                return parent(m >> 2, n >> 2);
            }
            if (u < t && u < v && u < w) {
                return parent((m + 4) >> 2, n >> 2) & 0xFF;
            }
            if (v < t && v < u && v < w) {
                return parent(m >> 2, (n + 4) >> 2);
            }
            return parent((m + 4) >> 2, (n + 4) >> 2) & 0xFF;
        }, parent);
}

// Java BiomeLayers.stack — apply `count` ScaleLayer.NORMAL wraps with
// salts seedBase + i.
util::LayerFactory stackScales(std::int64_t worldSeed, std::int64_t seedBase,
                               util::LayerFactory parent, int count) {
    for (int i = 0; i < count; ++i) {
        parent = layer::scaleLayer(false, worldSeed, seedBase + i,
                                   std::move(parent));
    }
    return parent;
}

} // namespace

// ============================================================
// Public layer factories (LayersInternal.h)
// ============================================================
util::LayerFactory layer::addHillsLayer(std::int64_t seed, std::int64_t salt,
                                        util::LayerFactory land,
                                        util::LayerFactory hills) {
    return addHillsImpl(seed, salt, std::move(land), std::move(hills));
}

util::LayerFactory layer::cellScaleLayer(std::int64_t seed, std::int64_t salt,
                                         util::LayerFactory parent) {
    return cellScaleImpl(seed, salt, std::move(parent));
}

// ============================================================
// BiomeLayers.build — the full VanillaLayeredBiomeSource stack for
// generatorType=DEFAULT, biomeSize=4, riverSize=4, forcedBiome=-1.
// Returns {noiseGenSampler, cellScaledSampler} (Java indices 0 and 1;
// index 2 aliases index 0 and is unused by VanillaLayeredBiomeSource).
// ============================================================
LayeredBiomeSamplers buildLayeredBiomeSamplers(std::int64_t seed) {
    // Shared prefix: continent -> zoom/edge chain -> climate biomes ->
    // mushroom islands -> deep oceans.
    util::LayerFactory lf = layer::continentLayer(seed, 1);
    lf = layer::scaleLayer(true, seed, 2000, std::move(lf));   // FUZZY
    lf = layer::increaseEdgeCurvatureLayer(seed, 1, std::move(lf));
    lf = layer::scaleLayer(false, seed, 2001, std::move(lf));  // NORMAL
    lf = layer::increaseEdgeCurvatureLayer(seed, 2, std::move(lf));
    lf = layer::increaseEdgeCurvatureLayer(seed, 50, std::move(lf));
    lf = layer::increaseEdgeCurvatureLayer(seed, 70, std::move(lf));
    lf = layer::addIslandLayer(seed, 2, std::move(lf));

    // Ocean temperature branch (6 NORMAL scales, salts 2001..2006).
    util::LayerFactory oceanTemp = layer::oceanTemperatureLayer(seed, 2);
    oceanTemp = stackScales(seed, 2001, std::move(oceanTemp), 6);

    lf = layer::addColdClimatesLayer(seed, 2, std::move(lf));
    lf = layer::increaseEdgeCurvatureLayer(seed, 3, std::move(lf));
    lf = layer::addTemperateBiomesLayer(seed, 2, std::move(lf));
    lf = layer::addCoolBiomesLayer(seed, 2, std::move(lf));
    lf = layer::addSpecialBiomesLayer(seed, 3, std::move(lf));
    lf = layer::scaleLayer(false, seed, 2002, std::move(lf));
    lf = layer::scaleLayer(false, seed, 2003, std::move(lf));
    lf = layer::increaseEdgeCurvatureLayer(seed, 4, std::move(lf));
    lf = layer::addMushroomIslandLayer(seed, 5, std::move(lf));
    lf = layer::addDeepOceanLayer(seed, 4, std::move(lf));

    // ---- Land branch (layerFactory4 in Java) ----
    util::LayerFactory land = lf;
    util::LayerFactory rivers = lf;

    // River branch: SimpleLandNoise -> scales -> NoiseToRiver -> shore.
    rivers = stackScales(seed, 1000, std::move(rivers), 0);  // no-op (count=0)
    rivers = layer::simpleLandNoiseLayer(seed, 100, std::move(rivers));

    land = layer::setBaseBiomesLayer(seed, 200, std::move(land));
    land = layer::addBambooJungleLayer(seed, 1001, std::move(land));
    land = stackScales(seed, 1000, std::move(land), 2);
    land = layer::easeBiomeEdgeLayer(seed, 1000, std::move(land));

    // Hills noise branch for AddHillsLayer (layerFactory5).
    util::LayerFactory hillsNoise = rivers;
    hillsNoise = stackScales(seed, 1000, std::move(hillsNoise), 2);

    land = layer::addHillsLayer(seed, 1000, std::move(land),
                                std::move(hillsNoise));

    rivers = stackScales(seed, 1000, std::move(rivers), 2);
    rivers = stackScales(seed, 1000, std::move(rivers), 4);  // riverSize=4
    rivers = layer::noiseToRiverLayer(seed, 1, std::move(rivers));
    rivers = layer::smoothenShorelineLayer(seed, 1000, std::move(rivers));

    land = layer::addSunflowerPlainsLayer(seed, 1001, std::move(land));

    // biomeSize=4 zoom loop.
    for (int k = 0; k < 4; ++k) {
        land = layer::scaleLayer(false, seed, 1000 + k, std::move(land));
        if (k == 0) {
            land = layer::increaseEdgeCurvatureLayer(seed, 3, std::move(land));
        }
        if (k == 1) {  // k != 1 && i != 1 -> continue; i=4 so only k==1
            land = layer::addEdgeBiomesLayer(seed, 1000, std::move(land));
        }
    }
    land = layer::smoothenShorelineLayer(seed, 1000, std::move(land));
    land = layer::addRiversLayer(seed, 100, std::move(land),
                                 std::move(rivers));
    land = layer::applyOceanTemperatureLayer(seed, 100, std::move(land),
                                             std::move(oceanTemp));

    LayeredBiomeSamplers out;
    out.noiseGen = land();          // biomeSampler (getBiomeForNoiseGen)
    out.cell = layer::cellScaleLayer(seed, 10, land)();  // biomeLayer (getBiome)
    return out;
}

// ============================================================
// Process-wide per-seed cache (Java builds one VanillaLayeredBiomeSource
// per world; the layer caches make repeat sampling cheap).
// ============================================================
namespace {
std::mutex g_biomeCacheMutex;
std::unordered_map<std::int64_t,
                   std::shared_ptr<LayeredBiomeSamplers>> g_biomeCache;
}

std::shared_ptr<const LayeredBiomeSamplers> layeredBiomes(std::int64_t seed) {
    // Fast path: callers sample thousands of cells per chunk volume with
    // a constant seed — a thread-local last-seed cache turns the global
    // mutex + hash lookup into a single compare. shared_ptr keeps the
    // samplers alive even if the global cache is cleared underneath.
    static thread_local std::int64_t tl_seed = INT64_MIN;
    static thread_local std::shared_ptr<const LayeredBiomeSamplers> tl_ptr;
    if (tl_seed == seed && tl_ptr) return tl_ptr;
    std::shared_ptr<const LayeredBiomeSamplers> result;
    {
        std::lock_guard<std::mutex> lock(g_biomeCacheMutex);
        auto it = g_biomeCache.find(seed);
        if (it == g_biomeCache.end()) {
            it = g_biomeCache
                     .emplace(seed, std::make_shared<LayeredBiomeSamplers>(
                                       buildLayeredBiomeSamplers(seed)))
                     .first;
        }
        result = it->second;
    }
    tl_seed = seed;
    tl_ptr = result;
    return result;
}

void clearLayeredBiomeCache() {
    std::lock_guard<std::mutex> lock(g_biomeCacheMutex);
    g_biomeCache.clear();
}

} // namespace world::gen
