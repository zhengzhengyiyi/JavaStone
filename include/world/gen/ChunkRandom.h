#pragma once

#include "util/Random.h"
#include <cstdint>

namespace world {
namespace gen {

/**
 * ChunkRandom extends Random with chunk-specific seed methods.
 * This mirrors the Java ChunkRandom class from Minecraft.
 */
class ChunkRandom : public Random {
public:
    ChunkRandom();
    ChunkRandom(int64_t seed);

    void consume(int count);
    int next(int bits);
    int64_t setSeed(int x, int z);
    int64_t setSeed(int64_t worldSeed, int x, int z);
    int64_t setFeatureSeed(int64_t worldSeed, int index, int step);
    int64_t setStructureSeed(int64_t worldSeed, int x, int z);
    int64_t setStructureSeed(int64_t worldSeed, int x, int z, int seedModifier);

    static Random* create(int x, int z, int64_t worldSeed, int64_t localSeed);

private:
    int sampleCount_;
};

} // namespace gen
} // namespace world
