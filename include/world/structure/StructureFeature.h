#pragma once

#include <cstdint>
#include <utility>

namespace world::structure {

class StructureFeature {
public:
    static int floorDiv(int value, int divisor);
    static std::pair<int, int> getSpacedStartChunk(std::int64_t worldSeed,
                                                   int chunkX, int chunkZ,
                                                   int spacing, int separation,
                                                   int seedModifier,
                                                   bool averagePairs = false);
};

} // namespace world::structure
