#pragma once

#include "world/gen/chunk/ChunkGenerator.h"
#include "world/gen/chunk/ChunkGeneratorConfig.h"

namespace world {
namespace gen {
namespace chunk {

/**
 * OverworldChunkGenerator generates standard overworld chunks.
 * This mirrors the Java OverworldChunkGenerator class from Minecraft.
 * DISABLED: Requires template-based ChunkGenerator, currently using simplified version
 */
/*
class OverworldChunkGenerator : public ChunkGenerator<ChunkGeneratorConfig> {
public:
    OverworldChunkGenerator(IWorld* world, BiomeSource* biomeSource, ChunkGeneratorConfig* config);

    // Override abstract methods
    void buildSurface(Chunk* chunk) override;
    void populateNoise(IWorld* world, Chunk* chunk) override;
    int getSpawnHeight() override;

    // Override entity spawning
    void populateEntities(ChunkRegion* region) override;
    void spawnEntities(ServerWorld* world, bool spawnMonsters, bool spawnAnimals) override;

private:
    bool amplified_;
};
*/

} // namespace chunk
} // namespace gen
} // namespace world
