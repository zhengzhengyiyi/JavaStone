#include "world/gen/ChunkRandom.h"

namespace world {
namespace gen {

ChunkRandom::ChunkRandom() : Random(), sampleCount_(0) {
}

ChunkRandom::ChunkRandom(int64_t seed) : Random(seed), sampleCount_(0) {
}

void ChunkRandom::consume(int count) {
    for (int i = 0; i < count; ++i) {
        Random::next(1);
    }
}

int ChunkRandom::next(int bits) {
    ++sampleCount_;
    return Random::next(bits);
}

int64_t ChunkRandom::setSeed(int x, int z) {
    int64_t l = static_cast<int64_t>(x) * 341873128712LL + static_cast<int64_t>(z) * 132897987541LL;
    Random::setSeed(l);
    return l;
}

int64_t ChunkRandom::setSeed(int64_t worldSeed, int x, int z) {
    Random::setSeed(worldSeed);
    int64_t l = nextLong() | 1LL;
    int64_t m = nextLong() | 1LL;
    int64_t n = static_cast<int64_t>(x) * l + static_cast<int64_t>(z) * m ^ worldSeed;
    Random::setSeed(n);
    return n;
}

int64_t ChunkRandom::setFeatureSeed(int64_t worldSeed, int index, int step) {
    int64_t l = worldSeed + static_cast<int64_t>(index) + static_cast<int64_t>(10000 * step);
    Random::setSeed(l);
    return l;
}

int64_t ChunkRandom::setStructureSeed(int64_t worldSeed, int x, int z) {
    Random::setSeed(worldSeed);
    int64_t l = nextLong();
    int64_t m = nextLong();
    int64_t n = static_cast<int64_t>(x) * l ^ static_cast<int64_t>(z) * m ^ worldSeed;
    Random::setSeed(n);
    return n;
}

int64_t ChunkRandom::setStructureSeed(int64_t worldSeed, int x, int z, int seedModifier) {
    int64_t l = static_cast<int64_t>(x) * 341873128712LL + static_cast<int64_t>(z) * 132897987541LL + worldSeed + static_cast<int64_t>(seedModifier);
    Random::setSeed(l);
    return l;
}

Random* ChunkRandom::create(int x, int z, int64_t worldSeed, int64_t localSeed) {
    int64_t seed = worldSeed + static_cast<int64_t>(x * x * 4987142) + static_cast<int64_t>(x * 5947611) + 
                  static_cast<int64_t>(z * z) * 4392871LL + static_cast<int64_t>(z * 389711) ^ localSeed;
    return new Random(seed);
}

} // namespace gen
} // namespace world
