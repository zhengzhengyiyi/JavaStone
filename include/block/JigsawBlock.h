#pragma once

#include "block/Block.h"
#include "util/math/Direction.h"

#include <memory>

namespace block {

class JigsawBlock : public Block {
public:
    JigsawBlock(Block::Settings* settings);

    static std::shared_ptr<Block> create();
    // BlockState rotate(const BlockState& state, util::BlockRotation rotation) const override;

    // static bool attachmentMatches(const StructureBlockInfo& info1, const StructureBlockInfo& info2);
};

} // namespace block
