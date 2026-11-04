#include "world/structure/processor/JigsawReplacementStructureProcessor.h"
#include "world/structure/Structure.h"

namespace world::structure {
namespace processor {

std::shared_ptr<StructureBlockInfo> JigsawReplacementStructureProcessor::process(CollisionView* var1,
                                                                             const Math::BlockPos& var2,
                                                                             const StructureBlockInfo& var3,
                                                                             const StructureBlockInfo& var4,
                                                                             StructurePlacementData& var5) {
    // TODO: Replace jigsaw blocks with matching blocks
    return std::make_shared<StructureBlockInfo>(var3);
}

std::shared_ptr<StructureProcessorType> JigsawReplacementStructureProcessor::getType() {
    return StructureProcessorTypes::JIGSAW_REPLACEMENT;
}

} // namespace processor
} // namespace world::structure

