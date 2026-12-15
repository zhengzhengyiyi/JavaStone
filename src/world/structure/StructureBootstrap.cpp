#include "world/structure/StructureBootstrap.h"
#include "world/structure/StructureRegistry.h"
#include "world/structure/pool/StructurePoolBasedGenerator.h"
#include "world/structure/PlainsVillageData.h"
#include "world/structure/DesertVillageData.h"
#include "world/structure/SavannaVillageData.h"
#include "world/structure/SnowyVillageData.h"
#include "world/structure/TaigaVillageData.h"
#include "world/structure/processor/BlockIgnoreStructureProcessor.h"

namespace world::structure {

void StructureBootstrap::initialize() {
    // Initialize structure registry
    StructureRegistry::initialize();

    // Initialize village data classes (which register pools)
    PlainsVillageData::initialize();
    DesertVillageData::initialize();
    SavannaVillageData::initialize();
    SnowyVillageData::initialize();
    TaigaVillageData::initialize();

    // Java BlockIgnoreStructureProcessor statics (need Blocks registry).
    processor::BlockIgnoreStructureProcessor::initializeStatics();
}

} // namespace world::structure
