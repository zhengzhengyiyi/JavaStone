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

namespace processor {
class CollisionView;
class StructureProcessor;
}
class StructurePlacementData;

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

    // Java Structure.transformAround(BlockPos, mirror, rotation, pivot).
    static Math::BlockPos transformAround(const Math::BlockPos& pos,
                                          util::BlockMirror mirror,
                                          util::BlockRotation rotation,
                                          const Math::BlockPos& pivot);
    // Java Structure.transform(placementData, pos).
    static Math::BlockPos transform(const StructurePlacementData& data,
                                    const Math::BlockPos& pos);
    // Java Structure.process(world, pos, pos2, placementData, infos):
    // transforms each template block into world space and runs it
    // through every processor in placementData; nullptr drops the block.
    static std::vector<StructureBlockInfo> process(
        processor::CollisionView* world,
        const Math::BlockPos& pos,
        const Math::BlockPos& pos2,
        StructurePlacementData& placementData,
        const std::vector<StructureBlockInfo>& infos);
};

} // namespace world::structure
