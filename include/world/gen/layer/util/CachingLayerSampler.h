#pragma once

// Port of net.minecraft.world.biome.layer.util.CachingLayerSampler.

#include "world/gen/layer/util/Layer.h"

#include <cstdint>
#include <mutex>
#include <unordered_map>

namespace world::gen::layer::util {

class CachingLayerSampler {
public:
    // cache and mutex are shared per CachingLayerContext (Java shares the
    // Long2IntLinkedOpenHashMap across all samplers of one context and
    // synchronizes on it — the lock must be the shared one, not per-sampler).
    CachingLayerSampler(std::unordered_map<std::int64_t, int>& cache,
                        std::mutex& mutex, int cacheCapacity, Operator op);

    int sample(int x, int z);
    int getCapacity() const { return cacheCapacity_; }

private:
    Operator op_;
    std::unordered_map<std::int64_t, int>& cache_;
    std::mutex& mutex_;
    int cacheCapacity_;
};

// ChunkPos.toLong — packs (x, z) into a sortable long key.
inline std::int64_t chunkPosToLong(int x, int z) {
    return (static_cast<std::int64_t>(x) << 32) |
           (static_cast<std::int64_t>(z) & 0xFFFFFFFFLL);
}

} // namespace world::gen::layer::util
