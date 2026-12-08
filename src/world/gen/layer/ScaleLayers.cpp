#include "world/gen/layer/LayersInternal.h"

#include "world/gen/layer/type/CrossSamplingLayer.h"
#include "world/gen/layer/type/DiagonalCrossSamplingLayer.h"
#include "world/gen/layer/type/ParentedLayer.h"
#include "world/gen/layer/type/SouthEastSamplingLayer.h"
#include "world/gen/layer/util/CachingLayerContext.h"

namespace world::gen::layer {


// ============================================================
// ScaleLayer (ParentedLayer) — transformX/Z: x >> 1.
// NORMAL resolves majority-ish via choose chains; FUZZY always
// returns context.choose(i, j, k, l).
// ============================================================
util::LayerFactory scaleLayer(bool fuzzy, std::int64_t seed, std::int64_t salt,
                              util::LayerFactory parent) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::parentedLayer(ctx,
        [fuzzy](util::LayerSampleContext& context, util::Sampler& parent,
                int x, int z) -> int {
            const int tx = x >> 1;
            const int tz = z >> 1;
            const int i = parent(tx, tz);
            context.initSeed((x >> 1) << 1, (z >> 1) << 1);
            const int j = x & 1;
            const int k = z & 1;
            if (j == 0 && k == 0) return i;
            const int l = parent(tx, tz + 1);
            const int m = context.choose(i, l);
            if (j == 0 && k == 1) return m;
            const int n = parent(tx + 1, tz);
            const int o = context.choose(i, n);
            if (j == 1 && k == 0) return o;
            const int p = parent(tx + 1, tz + 1);
            if (fuzzy) return context.choose(i, n, l, p);
            // ScaleLayer.NORMAL.sample(context, i, n, l, p)
            if (n == l && l == p) return n;
            if (i == n && i == l) return i;
            if (i == n && i == p) return i;
            if (i == l && i == p) return i;
            if (i == n && l != p) return i;
            if (i == l && n != p) return i;
            if (i == p && n != l) return i;
            if (n == l && i != p) return n;
            if (n == p && i != l) return n;
            if (l == p && i != n) return l;
            return context.choose(i, n, l, p);
        }, parent);
}

// ============================================================
// IncreaseEdgeCurvatureLayer (DiagonalCrossSamplingLayer)
// ============================================================
util::LayerFactory increaseEdgeCurvatureLayer(std::int64_t seed, std::int64_t salt,
                                              util::LayerFactory parent) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::diagonalCrossLayer(ctx,
        [](util::LayerRandomnessSource& context, int sw, int se, int ne, int nw,
           int center) {
            if (!(isShallowOcean(center) &&
                  !(isShallowOcean(nw) && isShallowOcean(ne) &&
                    isShallowOcean(sw) && isShallowOcean(se)))) {
                int i = 1;
                int j = 1;
                if (!isShallowOcean(nw) && context.nextInt(i++) == 0) j = nw;
                if (!isShallowOcean(ne) && context.nextInt(i++) == 0) j = ne;
                if (!isShallowOcean(sw) && context.nextInt(i++) == 0) j = sw;
                if (!isShallowOcean(se) && context.nextInt(i++) == 0) j = se;
                if (context.nextInt(3) == 0) return j;
                return j == 4 ? 4 : center;
            }
            if (!isShallowOcean(center) &&
                (isShallowOcean(nw) || isShallowOcean(sw) ||
                 isShallowOcean(ne) || isShallowOcean(se)) &&
                context.nextInt(5) == 0) {
                if (isShallowOcean(nw)) return center == 4 ? 4 : nw;
                if (isShallowOcean(sw)) return center == 4 ? 4 : sw;
                if (isShallowOcean(ne)) return center == 4 ? 4 : ne;
                if (isShallowOcean(se)) return center == 4 ? 4 : se;
            }
            return center;
        }, parent);
}

// ============================================================
// AddIslandLayer (CrossSamplingLayer)
// ============================================================
util::LayerFactory addIslandLayer(std::int64_t seed, std::int64_t salt,
                                  util::LayerFactory parent) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::crossLayer(ctx,
        [](util::LayerRandomnessSource& context, int n, int e, int s, int w,
           int center) {
            if (isShallowOcean(center) && isShallowOcean(n) && isShallowOcean(e) &&
                isShallowOcean(w) && isShallowOcean(s) &&
                context.nextInt(2) == 0) {
                return 1;
            }
            return center;
        }, parent);
}

// ============================================================
// AddColdClimatesLayer (SouthEastSamplingLayer)
// ============================================================
util::LayerFactory addColdClimatesLayer(std::int64_t seed, std::int64_t salt,
                                        util::LayerFactory parent) {
    auto ctx = std::make_shared<util::CachingLayerContext>(25, seed, salt);
    return type::southEastLayer(ctx,
        [](util::LayerRandomnessSource& context, int se) {
            if (isShallowOcean(se)) return se;
            const int i = context.nextInt(6);
            if (i == 0) return 4;
            if (i == 1) return 3;
            return 1;
        }, parent);
}

} // namespace world::gen::layer
