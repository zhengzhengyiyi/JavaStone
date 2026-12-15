#pragma once

#include "world/structure/processor/StructureProcessor.h"
#include "world/structure/processor/StructureProcessorRule.h"

#include <vector>
#include <memory>

namespace world::structure {
namespace processor {

class RuleStructureProcessor : public StructureProcessor {
private:
    std::vector<std::shared_ptr<StructureProcessorRule>> rules;

public:
    explicit RuleStructureProcessor(const std::vector<std::shared_ptr<StructureProcessorRule>>& rules);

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
