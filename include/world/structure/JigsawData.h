#pragma once

#include "util/Identifier.h"
#include "util/math/Direction.h"
#include "util/BlockRotation.h"
#include "util/BlockMirror.h"
#include <string>
#include <memory>

namespace nbt {
class CompoundTag;
}

namespace world::structure {

class JigsawData {
public:
    std::shared_ptr<util::Identifier> targetPool;
    std::string targetName;
    util::math::Direction facing;
    std::shared_ptr<util::Identifier> pool;
    std::string name;
    util::BlockRotation rotation;
    util::BlockMirror mirror;

    JigsawData(const std::string& targetPool, const std::string& targetName,
               util::math::Direction facing, const std::string& pool, const std::string& name,
               util::BlockRotation rotation, util::BlockMirror mirror);

    static std::shared_ptr<JigsawData> fromNBT(std::shared_ptr<nbt::CompoundTag> nbt);
};

} // namespace world::structure
