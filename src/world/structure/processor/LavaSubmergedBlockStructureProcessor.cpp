#include "world/structure/processor/LavaSubmergedBlockStructureProcessor.h"
#include "world/structure/processor/StructureProcessorType.h"
#include "world/structure/Structure.h"
#include "world/structure/processor/CollisionView.h"
#include "block/Blocks.h"
#include "block/BlockState.h"

#include <memory>

namespace world::structure {
namespace processor {

std::shared_ptr<LavaSubmergedBlockStructureProcessor>
    LavaSubmergedBlockStructureProcessor::INSTANCE =
        std::make_shared<LavaSubmergedBlockStructureProcessor>();

std::shared_ptr<StructureBlockInfo>
LavaSubmergedBlockStructureProcessor::process(
    CollisionView* world, const Math::BlockPos& pos,
    const Math::BlockPos& pos2,
    const StructureBlockInfo& structureBlockInfo,
    const StructureBlockInfo& structureBlockInfo2,
    StructurePlacementData& placementData) {
    // Java: if the world position is lava and the template block is not
    // a full cube, replace it with lava.
    const block::BlockState worldState =
        world ? world->getBlockState(structureBlockInfo2.pos)
              : block::BlockState();
    const auto worldBlock = worldState.getBlock();
    const bool inLava = worldBlock &&
        worldBlock->getIdentifier() == "minecraft:lava";
    if (!inLava) {
        return std::make_shared<StructureBlockInfo>(structureBlockInfo2);
    }
    const auto stateBlock = structureBlockInfo2.state.getBlock();
    // isShapeFullCube approximation: opaque full cubes stay; everything
    // else (rails, torches, carpets, ...) becomes lava.
    if (stateBlock && stateBlock->isOpaqueCube()) {
        return std::make_shared<StructureBlockInfo>(structureBlockInfo2);
    }
    block::BlockState lavaState(
        block::Block::forName("minecraft:lava"),
        static_cast<int>(block::Blocks::fromName("minecraft:lava").id));
    return std::make_shared<StructureBlockInfo>(
        structureBlockInfo2.pos, lavaState, structureBlockInfo2.tag);
}

std::shared_ptr<StructureProcessorType>
LavaSubmergedBlockStructureProcessor::getType() {
    return StructureProcessorTypes::LAVA_SUBMERGED_BLOCK;
}

} // namespace processor
} // namespace world::structure
