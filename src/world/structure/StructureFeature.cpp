#include "world/structure/StructureFeature.h"

#include "world/gen/ChunkRandom.h"

namespace world::structure {

int StructureFeature::floorDiv(int value, int divisor) {
    int quotient = value / divisor;
    if (value % divisor < 0) --quotient;
    return quotient;
}

std::pair<int, int> StructureFeature::getSpacedStartChunk(std::int64_t worldSeed,
                                                           int chunkX, int chunkZ,
                                                           int spacing, int separation,
                                                           int seedModifier,
                                                           bool averagePairs) {
    const int regionX = floorDiv(chunkX, spacing);
    const int regionZ = floorDiv(chunkZ, spacing);
    gen::ChunkRandom random;
    random.setStructureSeed(worldSeed, regionX, regionZ, seedModifier);
    const int range = spacing - separation;
    if (averagePairs) {
        // Java EndCityFeature.getStart: (nextInt(range) + nextInt(range)) / 2
        // per axis — a triangular offset distribution, not uniform.
        return {regionX * spacing +
                    (random.nextInt(range) + random.nextInt(range)) / 2,
                regionZ * spacing +
                    (random.nextInt(range) + random.nextInt(range)) / 2};
    }
    return {regionX * spacing + random.nextInt(range),
            regionZ * spacing + random.nextInt(range)};
}

} // namespace world::structure
