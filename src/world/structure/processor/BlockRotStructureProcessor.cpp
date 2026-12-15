#include "world/structure/processor/BlockRotStructureProcessor.h"
#include "world/structure/processor/StructureProcessorType.h"
#include "world/structure/Structure.h"

#include <random>

namespace world::structure {
namespace processor {

BlockRotStructureProcessor::BlockRotStructureProcessor(float integrity)
    : integrity(integrity) {}

std::shared_ptr<StructureBlockInfo> BlockRotStructureProcessor::process(
    CollisionView* world, const Math::BlockPos& pos,
    const Math::BlockPos& pos2,
    const StructureBlockInfo& structureBlockInfo,
    const StructureBlockInfo& structureBlockInfo2,
    StructurePlacementData& placementData) {
    // Java: random seeded per info2.pos; keep the block when
    // integrity >= 1 or nextFloat <= integrity, else drop (null).
    auto random = placementData.getRandom(&structureBlockInfo2.pos);
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    if (integrity >= 1.0f || dist(*random) <= integrity) {
        return std::make_shared<StructureBlockInfo>(structureBlockInfo2);
    }
    return nullptr;
}

std::shared_ptr<StructureProcessorType> BlockRotStructureProcessor::getType() {
    return StructureProcessorTypes::BLOCK_ROT;
}

} // namespace processor
} // namespace world::structure
