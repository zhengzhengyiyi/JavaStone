#pragma once

#include "world/gen/chunk/ChunkGenerator.h"
#include "world/gen/chunk/ChunkGeneratorConfig.h"

namespace world {
namespace gen {
namespace chunk {

/**
 * FlatChunkGenerator generates flat superflat worlds.
 * This mirrors the Java FlatChunkGenerator class from Minecraft.
 * DISABLED: Requires template-based ChunkGenerator, currently using simplified version
 */
/*
class FlatChunkGenerator : public ChunkGenerator<ChunkGeneratorConfig> {
public:
    FlatChunkGenerator(IWorld* world, BiomeSource* biomeSource, ChunkGeneratorConfig* config);

    // Override abstract methods
    void buildSurface(Chunk* chunk) override;
    void populateNoise(IWorld* world, Chunk* chunk) override;
    int getSpawnHeight() override;

    // Override entity spawning
    void populateEntities(ChunkRegion* region) override;
    void spawnEntities(ServerWorld* world, bool spawnMonsters, bool spawnAnimals) override;

private:
    // Biome* biome_; // Placeholder - would be set from config
};
*/

} // namespace chunk
} // namespace gen
} // namespace world
