#include "world/structure/processor/NopStructureProcessor.h"
#include "world/structure/Structure.h"

namespace world::structure {
namespace processor {

std::shared_ptr<StructureBlockInfo> NopStructureProcessor::process(CollisionView* var1,
                                                                   const Math::BlockPos& var2,
                                                                   const StructureBlockInfo& var3,
                                                                   const StructureBlockInfo& var4,
                                                                   StructurePlacementData& var5) {
    return std::make_shared<StructureBlockInfo>(var3);
}

std::shared_ptr<StructureProcessorType> NopStructureProcessor::getType() {
    return StructureProcessorTypes::NOP;
}

} // namespace processor
} // namespace world::structure

