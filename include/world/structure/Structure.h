#pragma once

#include "world/structure/StructureBlockInfo.h"
#include "world/structure/JigsawData.h"
#include "util/math/BlockPos.h"
#include "util/BlockRotation.h"
#include "util/BlockMirror.h"
#include "util/math/Box.h"
#include <vector>
#include <memory>

namespace world::structure {

class Structure {
public:
    std::vector<StructureBlockInfo> palette;
    std::vector<std::vector<StructureBlockInfo>> blocks;
    std::vector<std::shared_ptr<JigsawData>> jigsawBlocks;
    Math::BlockBox boundingBox;

    Structure();

    void rotate(util::BlockRotation rotation);
    void mirror(util::BlockMirror mirror);
    void setBlockInfos(const std::vector<StructureBlockInfo>& infos);

    static std::shared_ptr<Structure> read(std::shared_ptr<nbt::CompoundTag> nbt);
};

} // namespace world::structure
