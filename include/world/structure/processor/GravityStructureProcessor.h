#pragma once

#include "world/structure/processor/StructureProcessor.h"
#include "world/structure/processor/StructureProcessorType.h"
#include "world/Heightmap.h"

namespace world::structure {
namespace processor {

class GravityStructureProcessor : public StructureProcessor {
private:
    Heightmap::Type heightmap;
    int offset;

public:
    GravityStructureProcessor(Heightmap::Type heightmap, int offset);

    std::shared_ptr<StructureBlockInfo> process(CollisionView* world,
                                               const Math::BlockPos& pos,
                                               const Math::BlockPos& pos2,
                                               const StructureBlockInfo& structureBlockInfo,
                                               const StructureBlockInfo& structureBlockInfo2,
                                               StructurePlacementData& placementData) override;

    std::shared_ptr<StructureProcessorType> getType() override;
};

} // namespace processor
} // namespace world::structure
