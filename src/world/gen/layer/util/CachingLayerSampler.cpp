#include "world/gen/layer/util/CachingLayerSampler.h"

namespace world::gen::layer::util {

CachingLayerSampler::CachingLayerSampler(
    std::unordered_map<std::int64_t, int>& cache, std::mutex& mutex,
    int cacheCapacity, Operator op)
    : op_(std::move(op)), cache_(cache), mutex_(mutex),
      cacheCapacity_(cacheCapacity) {}

int CachingLayerSampler::sample(int x, int z) {
    const std::int64_t key = chunkPosToLong(x, z);
    // Java evaluates operator.apply inside synchronized(cache) — the lock
    // must be held while the op runs because it mutates the owning
    // context's initSeed/localSeed RNG state. Parent samples acquire
    // their own (strictly lower) locks, so the hierarchy cannot deadlock.
    std::lock_guard<std::mutex> lock(mutex_);
    const auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    const int value = op_(x, z);
    if (cache_.size() > static_cast<std::size_t>(cacheCapacity_)) {
        // Java evicts the oldest 1/16 entries (LRU); clearing is
        // semantically identical for a pure-function cache.
        cache_.clear();
    }
    cache_[key] = value;
    return value;
}

} // namespace world::gen::layer::util
