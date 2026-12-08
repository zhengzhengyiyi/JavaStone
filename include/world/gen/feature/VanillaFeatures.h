#pragma once

#include <cstdint>

namespace world::gen::feature {

class FeatureWorld;

// Port of net.minecraft.world.gen.chunk.ChunkGenerator#generateFeatures +
// Biome#generateFeatureStep: seeds a ChunkRandom per chunk, looks up the
// biome at the chunk center, then runs every configured feature of every
// GenerationStep.Feature in declaration order with Java's
// setFeatureSeed(worldSeed=m, index, stepOrdinal) seeding.
//
// chunkX/chunkZ are chunk coordinates; the feature positions are seeded
// from the chunk's block-space origin (chunkX*16, chunkZ*16) like Java.
void generateVanillaFeatures(FeatureWorld& world, std::int64_t worldSeed,
                             int chunkX, int chunkZ);

} // namespace world::gen::feature
