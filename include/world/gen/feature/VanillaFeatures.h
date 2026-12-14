#pragma once

#include "util/math/BlockPos.h"

#include <cstdint>
#include <string>
#include <vector>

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

// Replicates ONLY one configured feature's decorator roll for a chunk,
// using the exact same per-feature RNG sequence generateVanillaFeatures
// uses — lets callers (the speedrun seed search, /locatefeature) find
// chunks that will attempt a feature without generating the chunk
// volume. decoratorName is the registry name ("lava_lake",
// "water_lake", ...); returns the decorator's candidate positions
// (usually empty or one entry). biomeName is the un-namespaced biome
// key ("plains", "desert", ...).
std::vector<Math::BlockPos> decoratedFeaturePositions(
    std::int64_t worldSeed, int chunkX, int chunkZ,
    const std::string& biomeName, const std::string& decoratorName);

// lava_lake convenience wrapper — see decoratedFeaturePositions.
inline std::vector<Math::BlockPos> lavaLakePositions(
        std::int64_t worldSeed, int chunkX, int chunkZ,
        const std::string& biomeName) {
    return decoratedFeaturePositions(worldSeed, chunkX, chunkZ, biomeName,
                                     "lava_lake");
}

} // namespace world::gen::feature
