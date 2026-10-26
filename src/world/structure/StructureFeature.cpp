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
                                                           int seedModifier) {
    const int regionX = floorDiv(chunkX, spacing);
    const int regionZ = floorDiv(chunkZ, spacing);
    gen::ChunkRandom random;
    random.setStructureSeed(worldSeed, regionX, regionZ, seedModifier);
    return {regionX * spacing + random.nextInt(spacing - separation),
            regionZ * spacing + random.nextInt(spacing - separation)};
}

} // namespace world::structure
