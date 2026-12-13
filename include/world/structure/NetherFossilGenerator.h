#pragma once

#include "world/structure/StructureContext.h"

namespace world::structure {

// Java NetherFossilFeature + NetherFossilGenerator: buried fossil
// templates in soul sand valley, spacing 2 / separation 1 / salt 14357921.
class NetherFossilGenerator {
public:
    static void generate(StructureContext& context);
};

} // namespace world::structure
