#include "world/structure/JigsawData.h"
#include "nbt/CompoundTag.h"
#include "util/Identifier.h"
#include "util/math/Direction.h"
#include "util/BlockRotation.h"
#include "util/BlockMirror.h"

namespace world::structure {

JigsawData::JigsawData(const std::string& targetPool, const std::string& targetName,
                       util::math::Direction facing, const std::string& pool, const std::string& name,
                       util::BlockRotation rotation, util::BlockMirror mirror)
    : targetPool(util::Identifier::of(targetPool)), targetName(targetName), facing(facing),
      pool(util::Identifier::of(pool)), name(name), rotation(rotation), mirror(mirror) {}

std::shared_ptr<JigsawData> JigsawData::fromNBT(std::shared_ptr<nbt::CompoundTag> nbt) {
    std::string targetPool = nbt->getString("target_pool");
    std::string targetName = nbt->getString("target");
    std::string pool = nbt->getString("pool");
    std::string name = nbt->getString("name");
    
    int facingInt = nbt->getInt("facing");
    util::math::Direction facing = static_cast<util::math::Direction>(facingInt);
    
    int rotationInt = nbt->getInt("rotation");
    util::BlockRotation rotation = static_cast<util::BlockRotation>(rotationInt);
    
    int mirrorInt = nbt->getInt("mirror");
    util::BlockMirror mirror = static_cast<util::BlockMirror>(mirrorInt);
    
    return std::make_shared<JigsawData>(targetPool, targetName, facing, pool, name, rotation, mirror);
}

} // namespace world::structure
