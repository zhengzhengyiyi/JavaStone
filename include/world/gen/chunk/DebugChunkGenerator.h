#pragma once

#include "world/gen/chunk/ChunkGenerator.h"
#include "world/gen/chunk/ChunkGeneratorConfig.h"

namespace world {
namespace gen {
namespace chunk {

/**
 * DebugChunkGenerator generates debug worlds with all block states.
 * This mirrors the Java DebugChunkGenerator class from Minecraft.
 * DISABLED: Requires template-based ChunkGenerator, currently using simplified version
 */
/*
class DebugChunkGenerator : public ChunkGenerator<ChunkGeneratorConfig> {
public:
    DebugChunkGenerator(IWorld* world, BiomeSource* biomeSource, ChunkGeneratorConfig* config);

    // Override abstract methods
    void buildSurface(Chunk* chunk) override;
    void populateNoise(IWorld* world, Chunk* chunk) override;

    // Override other methods
    void carve(Chunk* chunk, int carverStep) override;
    void generateFeatures(ChunkRegion* region) override;
    int getSpawnHeight() override;

    // Static method to get block state at position
    static void* getBlockState(int x, int z);
};
*/

} // namespace chunk
} // namespace gen
} // namespace world
