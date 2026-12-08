#include "world/gen/layer/util/CachingLayerContext.h"

#include "util/Random.h"

namespace world::gen::layer::util {

namespace {
constexpr std::int64_t MULTIPLIER = 6364136223846793005LL;
constexpr std::int64_t ADDEND = 1442695040888963407LL;
}

CachingLayerContext::CachingLayerContext(int cacheCapacity, std::int64_t seed,
                                         std::int64_t salt)
    : cacheCapacity_(cacheCapacity) {
    // Java: initSeed = salt; then 3 rounds of
    //   initSeed = initSeed*initSeed*M + A; initSeed += salt
    initSeed_ = salt;
    initSeed_ = mixSeed(initSeed_, salt);
    initSeed_ = mixSeed(initSeed_, salt);
    initSeed_ = mixSeed(initSeed_, salt);
    initWorldSeed(seed);
}

std::int64_t CachingLayerContext::mixSeed(std::int64_t value, std::int64_t add) {
    value *= value * MULTIPLIER + ADDEND;
    value += add;
    return value;
}

void CachingLayerContext::initWorldSeed(std::int64_t seed) {
    worldSeed_ = seed;
    worldSeed_ = mixSeed(worldSeed_, initSeed_);
    worldSeed_ = mixSeed(worldSeed_, initSeed_);
    worldSeed_ = mixSeed(worldSeed_, initSeed_);
    Random random(seed);
    noise_ = std::make_unique<::util::noise::PerlinNoiseSampler>(random);
}

Sampler CachingLayerContext::createSampler(Operator op) {
    auto sampler = std::make_shared<CachingLayerSampler>(cache_, cacheMutex_, cacheCapacity_, std::move(op));
    Sampler out;
    out.capacity = cacheCapacity_;
    out.fn = [sampler](int x, int z) { return sampler->sample(x, z); };
    return out;
}

Sampler CachingLayerContext::createSampler(Operator op, Sampler parent) {
    // Java: capacity = min(1024, parent.capacity * 4)
    const int capacity = std::min(1024, parent.capacity * 4);
    auto sampler = std::make_shared<CachingLayerSampler>(cache_, cacheMutex_, capacity, std::move(op));
    Sampler out;
    out.capacity = capacity;
    out.fn = [sampler](int x, int z) { return sampler->sample(x, z); };
    return out;
}

Sampler CachingLayerContext::createSampler(Operator op, Sampler p1, Sampler p2) {
    // Java: capacity = min(1024, max(p1.capacity, p2.capacity) * 4)
    const int capacity = std::min(1024, std::max(p1.capacity, p2.capacity) * 4);
    auto sampler = std::make_shared<CachingLayerSampler>(cache_, cacheMutex_, capacity, std::move(op));
    Sampler out;
    out.capacity = capacity;
    out.fn = [sampler](int x, int z) { return sampler->sample(x, z); };
    return out;
}

void CachingLayerContext::initSeed(std::int64_t x, std::int64_t z) {
    localSeed_ = worldSeed_;
    localSeed_ = mixSeed(localSeed_, x);
    localSeed_ = mixSeed(localSeed_, z);
    localSeed_ = mixSeed(localSeed_, x);
    localSeed_ = mixSeed(localSeed_, z);
}

int CachingLayerContext::nextInt(int bound) {
    std::int64_t i = (localSeed_ >> 24) % bound;
    if (i < 0) i += bound;
    localSeed_ = localSeed_ * (localSeed_ * MULTIPLIER + ADDEND);
    localSeed_ += worldSeed_;
    return static_cast<int>(i);
}

} // namespace world::gen::layer::util
