#include "world/structure/processor/BlockIgnoreStructureProcessor.h"
#include "world/structure/Structure.h"

namespace world::structure {
namespace processor {

std::shared_ptr<StructureBlockInfo> BlockIgnoreStructureProcessor::process(CollisionView* var1,
                                                                          const Math::BlockPos& var2,
                                                                          const StructureBlockInfo& var3,
                                                                          const StructureBlockInfo& var4,
                                                                          StructurePlacementData& var5) {
    // TODO: Implement block ignore logic
    return std::make_shared<StructureBlockInfo>(var3);
}

std::shared_ptr<StructureProcessorType> BlockIgnoreStructureProcessor::getType() {
    return StructureProcessorTypes::BLOCK_IGNORE;
}

} // namespace processor
} // namespace world::structure

