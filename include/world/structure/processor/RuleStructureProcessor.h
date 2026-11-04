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

    std::shared_ptr<StructureBlockInfo> process(CollisionView* var1,
                                               const Math::BlockPos& var2,
                                               const StructureBlockInfo& var3,
                                               const StructureBlockInfo& var4,
                                               StructurePlacementData& var5) override;

    std::shared_ptr<StructureProcessorType> getType() override;
};

} // namespace processor
} // namespace world::structure
