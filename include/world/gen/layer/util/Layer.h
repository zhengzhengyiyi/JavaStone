#pragma once

// Port of net.minecraft.world.biome.layer.util — the layer sampling
// framework used by VanillaLayeredBiomeSource (Java 1.14.4).

#include "util/noise/NoiseSampler.h"

#include <cstdint>
#include <functional>
#include <memory>
#include <type_traits>
#include <utility>

namespace world::gen::layer::util {

// LayerSampler — (x, z) -> sampled value. Carries the cache capacity like
// Java's CachingLayerSampler.getCapacity() (used to size child caches).
struct Sampler {
    std::function<int(int, int)> fn;
    int capacity = 25;

    Sampler() = default;
    Sampler(const Sampler&) = default;
    Sampler(Sampler&&) = default;
    Sampler& operator=(const Sampler&) = default;
    Sampler& operator=(Sampler&&) = default;
    template <typename F,
              typename = std::enable_if_t<!std::is_same_v<std::decay_t<F>, Sampler>>>
    Sampler(F&& f) : fn(std::forward<F>(f)) {}

    int operator()(int x, int z) const { return fn(x, z); }
    explicit operator bool() const { return static_cast<bool>(fn); }
};

// LayerOperator — raw (x, z) -> value function before caching.
using Operator = Sampler;

// LayerRandomnessSource — per-sample deterministic RNG + noise access.
struct LayerRandomnessSource {
    virtual ~LayerRandomnessSource() = default;
    virtual int nextInt(int bound) = 0;
    virtual ::util::noise::PerlinNoiseSampler* noiseSampler() = 0;
};

// LayerSampleContext — extends LayerRandomnessSource with seed control and
// sampler factories (Java LayerSampleContext).
struct LayerSampleContext : LayerRandomnessSource {
    virtual void initSeed(std::int64_t x, std::int64_t z) = 0;
    virtual Sampler createSampler(Operator op) = 0;
    virtual Sampler createSampler(Operator op, Sampler parent) = 0;
    virtual Sampler createSampler(Operator op, Sampler p1, Sampler p2) = 0;

    int choose(int a, int b) { return nextInt(2) == 0 ? a : b; }
    int choose(int a, int b, int c, int d) {
        const int i = nextInt(4);
        if (i == 0) return a;
        if (i == 1) return b;
        if (i == 2) return c;
        return d;
    }
};

// LayerFactory — deferred sampler construction (Java LayerFactory).
using LayerFactory = std::function<Sampler()>;

// CoordinateTransformer — Java CoordinateTransformer.
struct CoordinateTransformer {
    virtual ~CoordinateTransformer() = default;
    virtual int transformX(int x) const = 0;
    virtual int transformZ(int z) const = 0;
};

// IdentityCoordinateTransformer — transformX/Z are identity.
struct IdentityCoordinateTransformer : CoordinateTransformer {
    int transformX(int x) const override { return x; }
    int transformZ(int z) const override { return z; }
};

// NorthWestCoordinateTransformer — transformX/Z subtract 1.
struct NorthWestCoordinateTransformer : CoordinateTransformer {
    int transformX(int x) const override { return x - 1; }
    int transformZ(int z) const override { return z - 1; }
};

} // namespace world::gen::layer::util
