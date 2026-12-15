#include "world/structure/processor/NopStructureProcessor.h"
#include "world/structure/processor/StructureProcessorType.h"
#include "world/structure/Structure.h"

namespace world::structure {
namespace processor {

std::shared_ptr<NopStructureProcessor> NopStructureProcessor::INSTANCE =
    std::make_shared<NopStructureProcessor>();

std::shared_ptr<StructureBlockInfo> NopStructureProcessor::process(
    CollisionView* world, const Math::BlockPos& pos,
    const Math::BlockPos& pos2,
    const StructureBlockInfo& structureBlockInfo,
    const StructureBlockInfo& structureBlockInfo2,
    StructurePlacementData& placementData) {
    // Java NopStructureProcessor: returns structureBlockInfo2 unchanged.
    return std::make_shared<StructureBlockInfo>(structureBlockInfo2);
}

std::shared_ptr<StructureProcessorType> NopStructureProcessor::getType() {
    return StructureProcessorTypes::NOP;
}

} // namespace processor
} // namespace world::structure
