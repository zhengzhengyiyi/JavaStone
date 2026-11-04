#include "world/structure/StructureBlockInfo.h"

namespace world::structure {

StructureBlockInfo::StructureBlockInfo(const Math::BlockPos& pos, const block::BlockState& state,
                                       std::shared_ptr<nbt::CompoundTag> tag)
    : pos(pos), state(state), tag(tag) {}

StructureBlockInfo::StructureBlockInfo(const block::BlockState& state, std::shared_ptr<nbt::CompoundTag> tag)
    : pos(Math::BlockPos(0, 0, 0)), state(state), tag(tag) {}

} // namespace world::structure
