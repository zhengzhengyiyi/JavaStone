#pragma once

#include "world/structure/Structure.h"
#include "world/structure/StructurePlacementData.h"
#include "util/math/BlockPos.h"

#include <memory>

namespace world::structure {
namespace processor {

class CollisionView;
class StructureProcessorType;

class StructureProcessor {
public:
    virtual ~StructureProcessor() = default;

    // Java StructureProcessor.process(world, pos, pos2, info, info2,
    // placementData): pos is the structure origin, pos2 the secondary
    // anchor pos; info is the untransformed template block and info2 the
    // transformed world-space block. A nullptr return drops the block.
    virtual std::shared_ptr<StructureBlockInfo> process(CollisionView* world,
                                                        const Math::BlockPos& pos,
                                                        const Math::BlockPos& pos2,
                                                        const StructureBlockInfo& structureBlockInfo,
                                                        const StructureBlockInfo& structureBlockInfo2,
                                                        StructurePlacementData& placementData) = 0;

    virtual std::shared_ptr<StructureProcessorType> getType() = 0;
};

} // namespace processor
} // namespace world::structure
