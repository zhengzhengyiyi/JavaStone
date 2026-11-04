#include "world/structure/processor/GravityStructureProcessor.h"
#include "world/structure/Structure.h"
#include "world/Heightmap.h"

namespace world::structure {
namespace processor {

std::shared_ptr<StructureBlockInfo> GravityStructureProcessor::process(CollisionView* var1,
                                                                       const Math::BlockPos& var2,
                                                                       const StructureBlockInfo& var3,
                                                                       const StructureBlockInfo& var4,
                                                                       StructurePlacementData& var5) {
    // TODO: Implement gravity - move block down to terrain surface
    return std::make_shared<StructureBlockInfo>(var3);
}

std::shared_ptr<StructureProcessorType> GravityStructureProcessor::getType() {
    return StructureProcessorTypes::GRAVITY;
}

} // namespace processor
} // namespace world::structure

