#include "world/structure/processor/BlockIgnoreStructureProcessor.h"
#include "world/structure/processor/StructureProcessorType.h"
#include "world/structure/Structure.h"
#include "block/Blocks.h"

#include <algorithm>

namespace world::structure {
namespace processor {

std::shared_ptr<BlockIgnoreStructureProcessor>
    BlockIgnoreStructureProcessor::IGNORE_STRUCTURE_BLOCKS;
std::shared_ptr<BlockIgnoreStructureProcessor>
    BlockIgnoreStructureProcessor::IGNORE_AIR;
std::shared_ptr<BlockIgnoreStructureProcessor>
    BlockIgnoreStructureProcessor::IGNORE_AIR_AND_STRUCTURE_BLOCKS;

BlockIgnoreStructureProcessor::BlockIgnoreStructureProcessor(
    const std::vector<std::shared_ptr<block::Block>>& blocks)
    : blocks(blocks) {}

BlockIgnoreStructureProcessor::BlockIgnoreStructureProcessor(
    const std::vector<std::shared_ptr<block::BlockState>>& blockStates) {
    blocks.reserve(blockStates.size());
    for (const auto& state : blockStates) {
        if (state && state->getBlock()) blocks.push_back(state->getBlock());
    }
}

std::shared_ptr<StructureBlockInfo> BlockIgnoreStructureProcessor::process(
    CollisionView* world, const Math::BlockPos& pos,
    const Math::BlockPos& pos2,
    const StructureBlockInfo& structureBlockInfo,
    const StructureBlockInfo& structureBlockInfo2,
    StructurePlacementData& placementData) {
    // Java: blocks.contains(info2.state.getBlock()) -> null.
    const auto stateBlock = structureBlockInfo2.state.getBlock();
    if (stateBlock &&
        std::find(blocks.begin(), blocks.end(), stateBlock) != blocks.end()) {
        return nullptr;
    }
    return std::make_shared<StructureBlockInfo>(structureBlockInfo2);
}

std::shared_ptr<StructureProcessorType> BlockIgnoreStructureProcessor::getType() {
    return StructureProcessorTypes::BLOCK_IGNORE;
}

void BlockIgnoreStructureProcessor::initializeStatics() {
    if (IGNORE_STRUCTURE_BLOCKS) return;
    // Java: {STRUCTURE_BLOCK}, {AIR}, {AIR, STRUCTURE_BLOCK}.
    IGNORE_STRUCTURE_BLOCKS = std::make_shared<BlockIgnoreStructureProcessor>(
        std::vector<std::shared_ptr<block::Block>>{
            block::Block::forName("minecraft:structure_block")});
    IGNORE_AIR = std::make_shared<BlockIgnoreStructureProcessor>(
        std::vector<std::shared_ptr<block::Block>>{block::Blocks::AIR});
    IGNORE_AIR_AND_STRUCTURE_BLOCKS =
        std::make_shared<BlockIgnoreStructureProcessor>(
            std::vector<std::shared_ptr<block::Block>>{
                block::Blocks::AIR,
                block::Block::forName("minecraft:structure_block")});
}

} // namespace processor
} // namespace world::structure
