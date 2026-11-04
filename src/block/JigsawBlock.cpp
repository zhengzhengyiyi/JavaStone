#include "block/JigsawBlock.h"
// #include "block/JigsawBlockEntity.h"
#include "util/BlockRotation.h"
#include "util/math/Direction.h"

namespace block {

JigsawBlock::JigsawBlock(Block::Settings* settings)
    : Block(settings) {}

std::shared_ptr<Block> JigsawBlock::create() {
    auto settings = Block::Settings::of();
    return std::make_shared<JigsawBlock>(&settings);
}

// BlockState rotation not implemented yet
// BlockState JigsawBlock::rotate(const BlockState& state, util::BlockRotation rotation) const {
//     auto facing = state.get<Math::Direction>("facing");
//     auto rotatedFacing = rotation.rotate(facing);
//     auto newState = state;
//     newState.set<Math::Direction>("facing", rotatedFacing);
//     return newState;
// }

// bool JigsawBlock::attachmentMatches(const StructureBlockInfo& info1, const StructureBlockInfo& info2) {
//     // TODO: Implement when BlockState is available
//     return false;
// }

} // namespace block
