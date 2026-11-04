#include "world/structure/processor/RuleStructureProcessor.h"
#include "world/structure/Structure.h"
#include <random>

namespace world::structure {
namespace processor {

RuleStructureProcessor::RuleStructureProcessor(const std::vector<std::shared_ptr<StructureProcessorRule>>& rules)
    : rules(rules) {}

std::shared_ptr<StructureBlockInfo> RuleStructureProcessor::process(CollisionView* var1,
                                                                       const Math::BlockPos& var2,
                                                                       const StructureBlockInfo& var3,
                                                                       const StructureBlockInfo& var4,
                                                                       StructurePlacementData& var5) {
    std::mt19937 random(var2.x ^ var2.z);
    for (const auto& rule : rules) {
        if (rule->test(var3.state, var4.state, random)) {
            return std::make_shared<StructureBlockInfo>(var3.pos, rule->getOutputState(), var3.tag);
        }
    }
    return std::make_shared<StructureBlockInfo>(var3);
}

std::shared_ptr<StructureProcessorType> RuleStructureProcessor::getType() {
    return StructureProcessorTypes::RULE;
}

} // namespace processor
} // namespace world::structure

