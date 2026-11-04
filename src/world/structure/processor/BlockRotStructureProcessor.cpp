#include "world/structure/processor/BlockRotStructureProcessor.h"
#include "world/structure/Structure.h"

namespace world::structure {
namespace processor {

std::shared_ptr<StructureBlockInfo> BlockRotStructureProcessor::process(CollisionView* var1,
                                                                          const Math::BlockPos& var2,
                                                                          const StructureBlockInfo& var3,
                                                                          const StructureBlockInfo& var4,
                                                                          StructurePlacementData& var5) {
    // TODO: Randomly remove blocks based on integrity
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    auto random = var5.getRandom(&var2);
    if (dist(*random) > integrity) {
        return std::make_shared<StructureBlockInfo>(var4);
    }
    return std::make_shared<StructureBlockInfo>(var3);
}

std::shared_ptr<StructureProcessorType> BlockRotStructureProcessor::getType() {
    return StructureProcessorTypes::BLOCK_ROT;
}

} // namespace processor
} // namespace world::structure

