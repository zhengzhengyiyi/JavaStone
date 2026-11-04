#pragma once

#include "util/math/BlockPos.h"
#include "block/BlockState.h"
#include "nbt/CompoundTag.h"
#include <memory>

namespace world::structure {

class StructureBlockInfo {
public:
    Math::BlockPos pos;
    block::BlockState state;
    std::shared_ptr<nbt::CompoundTag> tag;

    StructureBlockInfo(const Math::BlockPos& pos, const block::BlockState& state,
                       std::shared_ptr<nbt::CompoundTag> tag = nullptr);
    StructureBlockInfo(const block::BlockState& state, std::shared_ptr<nbt::CompoundTag> tag = nullptr);
};

} // namespace world::structure
