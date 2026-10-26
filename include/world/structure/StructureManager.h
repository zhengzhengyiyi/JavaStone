#pragma once

#include "world/structure/StructureContext.h"

#include <optional>
#include <string>

namespace world::structure {

struct LocatedStructure {
    std::string name;
    int x = 0;
    int z = 0;
    int distance = 0;
};

class StructureManager {
public:
    static void generateStructures(StructureContext& context);
    static std::optional<LocatedStructure> locateStructure(const std::string& name,
                                                           std::int64_t worldSeed,
                                                           int originX, int originZ,
                                                           int radiusChunks,
                                                           const BiomeLookup& biomeAt);
};

} // namespace world::structure
