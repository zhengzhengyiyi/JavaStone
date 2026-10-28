#include "util/Random.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <random>

Random::Random() {
    static std::atomic<std::uint64_t> seedUniquifier{8682522807148012ULL};
    const std::uint64_t uniqueSeed = seedUniquifier.fetch_add(1181783497276652981ULL,
                                                               std::memory_order_relaxed);
    const auto clockSeed = static_cast<std::uint64_t>(
        std::chrono::high_resolution_clock::now().time_since_epoch().count());
    std::uint64_t entropy = uniqueSeed ^ clockSeed;
    try {
        std::random_device source;
        entropy ^= (static_cast<std::uint64_t>(source()) << 32) ^ source();
    } catch (...) {
    }
    setSeed(static_cast<std::int64_t>(entropy));
}

Random::Random(int seed) {
    setSeed(static_cast<int64_t>(seed));
}

Random::Random(int64_t seed) {
    setSeed(seed);
}

void Random::setSeed(int64_t seed) {
    // Java: this.seed = (seed ^ 0x5DEECE66DL) & ((1L<<48)-1)
    seed_ = (seed ^ 0x5DEECE66DLL) & ((1LL << 48) - 1);
}

int Random::next(int bits) {
    seed_ = (seed_ * 0x5DEECE66DLL + 0xBLL) & ((1LL << 48) - 1);
    return static_cast<int>(seed_ >> (48 - bits));
}

int Random::nextInt() {
    return next(32);
}

int Random::nextInt(int bound) {
    if (bound <= 0) return 0;
    int bits, val;
    do {
        bits = next(31);
        val = bits % bound;
    } while (bits - val + (bound - 1) < 0);
    return val;
}

float Random::nextFloat() {
    return static_cast<float>(next(24)) / 16777216.0f;
}

double Random::nextDouble() {
    return ((static_cast<int64_t>(next(26)) << 27) + next(27)) / (double)(1LL << 53);
}

int64_t Random::nextLong() {
    const auto high = static_cast<std::int32_t>(next(32));
    const auto low = static_cast<std::int32_t>(next(32));
    const std::uint64_t bits = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(high)) << 32) +
                               static_cast<std::uint64_t>(static_cast<std::int64_t>(low));
    std::int64_t value = 0;
    std::memcpy(&value, &bits, sizeof(value));
    return value;
}

bool Random::nextBoolean() {
    return next(1) != 0;
}
