#pragma once

#include "world/gen/BiomeRegistry.h"

#include <cstdint>
#include <functional>
#include <vector>

namespace world::structure {

using BiomeLookup = std::function<const gen::BiomeDefinition&(int worldX, int worldZ)>;

struct StructureContext {
    std::vector<std::uint16_t>& blocks;
    const std::vector<int>& worldSurface;
    const std::vector<int>& oceanFloor;
    int originX;
    int originZ;
    int width;
    int depth;
    int minY;
    int height;
    std::int64_t worldSeed;
    // 0 = overworld, 1 = nether, 2 = end (matches world::Dimension).
    int dimension = 0;
    BiomeLookup biomeAt;
};

} // namespace world::structure
