#pragma once

#include "world/structure/processor/StructureProcessor.h"

#include <memory>

namespace world::structure {
namespace processor {

// Java LavaSubmergedBlockStructureProcessor: template blocks sitting in
// lava are replaced by lava unless they are full cubes.
class LavaSubmergedBlockStructureProcessor : public StructureProcessor {
public:
    static std::shared_ptr<LavaSubmergedBlockStructureProcessor> INSTANCE;

    LavaSubmergedBlockStructureProcessor() = default;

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
