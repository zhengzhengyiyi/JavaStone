#pragma once

// Port of net.minecraft.world.biome.layer.util.CachingLayerContext.

#include "world/gen/layer/util/CachingLayerSampler.h"
#include "world/gen/layer/util/Layer.h"

#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace world::gen::layer::util {

class CachingLayerContext final : public LayerSampleContext {
public:
    CachingLayerContext(int cacheCapacity, std::int64_t seed, std::int64_t salt);

    // LayerSampleContext
    Sampler createSampler(Operator op) override;
    Sampler createSampler(Operator op, Sampler parent) override;
    Sampler createSampler(Operator op, Sampler p1, Sampler p2) override;
    void initSeed(std::int64_t x, std::int64_t z) override;
    int nextInt(int bound) override;
    ::util::noise::PerlinNoiseSampler* noiseSampler() override { return noise_.get(); }

private:
    void initWorldSeed(std::int64_t seed);
    static std::int64_t mixSeed(std::int64_t value, std::int64_t add);

    std::unordered_map<std::int64_t, int> cache_;
    // Java synchronizes CachingLayerSampler.sample on the shared cache
    // object; all samplers of this context lock this mutex.
    std::mutex cacheMutex_;
    int cacheCapacity_;
    std::int64_t initSeed_ = 0;
    std::int64_t worldSeed_ = 0;
    std::int64_t localSeed_ = 0;
    std::unique_ptr<::util::noise::PerlinNoiseSampler> noise_;
};

} // namespace world::gen::layer::util
