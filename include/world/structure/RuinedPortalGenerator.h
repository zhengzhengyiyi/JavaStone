#pragma once

#include "world/structure/StructureContext.h"

namespace world::structure {

// Java RuinedPortalFeature + RuinedPortalStructurePiece: ruined nether
// portal templates scattered by biome type (standard/desert/jungle/swamp/
// mountain/ocean in the overworld, blackstone variant in the nether).
// Spacing 40 / separation 15 / salt 34222645 (StructuresConfig).
class RuinedPortalGenerator {
public:
    static void generate(StructureContext& context);       // overworld
    static void generateNether(StructureContext& context); // nether
};

} // namespace world::structure
