#include "util/Random.h"
#include <cstdlib>
#include <ctime>

Random::Random() {
    seed_ = static_cast<int64_t>(std::time(nullptr));
}

Random::Random(int seed) : seed_(seed) {
}

Random::Random(int64_t seed) : seed_(seed) {
}

void Random::setSeed(int64_t seed) {
    seed_ = seed;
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
    return (static_cast<int64_t>(next(32)) << 32) + next(32);
}

bool Random::nextBoolean() {
    return next(1) != 0;
}
