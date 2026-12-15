#pragma once

#include "world/structure/processor/StructureProcessor.h"

#include <memory>

namespace world::structure {
namespace processor {

// Java BlockAgeStructureProcessor: randomly mossifies / cracks stone
// brick elements in ruined-portal-style structures. `mossiness` is the
// 0..1 chance a processed block becomes the mossy variant.
class BlockAgeStructureProcessor : public StructureProcessor {
public:
    explicit BlockAgeStructureProcessor(float mossiness)
        : mossiness(mossiness) {}

    std::shared_ptr<StructureBlockInfo> process(
        CollisionView* world, const Math::BlockPos& pos,
        const Math::BlockPos& pos2,
        const StructureBlockInfo& structureBlockInfo,
        const StructureBlockInfo& structureBlockInfo2,
        StructurePlacementData& placementData) override;

    std::shared_ptr<StructureProcessorType> getType() override;

private:
    float mossiness;
};

} // namespace processor
} // namespace world::structure
