#pragma once

#include "world/structure/processor/StructureProcessor.h"

#include <memory>
#include <unordered_map>

namespace world::structure {
namespace processor {

// Java BlackstoneReplacementStructureProcessor: swaps overworld stone
// variants for their polished blackstone counterparts (used by bastion
// remnants), preserving stairs/slab facing-half-type properties.
class BlackstoneReplacementStructureProcessor : public StructureProcessor {
public:
    static std::shared_ptr<BlackstoneReplacementStructureProcessor> INSTANCE;

    BlackstoneReplacementStructureProcessor() = default;

    std::shared_ptr<StructureBlockInfo> process(
        CollisionView* world, const Math::BlockPos& pos,
        const Math::BlockPos& pos2,
        const StructureBlockInfo& structureBlockInfo,
        const StructureBlockInfo& structureBlockInfo2,
        StructurePlacementData& placementData) override;

    std::shared_ptr<StructureProcessorType> getType() override;
};

} // namespace processor
} // namespace world::structure
