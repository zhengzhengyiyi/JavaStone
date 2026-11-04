#include "world/structure/processor/StructureProcessorRule.h"
#include "world/structure/rule/RuleTest.h"

namespace world::structure {
namespace processor {

StructureProcessorRule::StructureProcessorRule(std::shared_ptr<rule::RuleTest> inputPredicate,
                                               std::shared_ptr<rule::RuleTest> locationPredicate,
                                               const block::BlockState& outputState,
                                               std::shared_ptr<CompoundTag> tag)
    : inputPredicate(inputPredicate), locationPredicate(locationPredicate), outputState(outputState), tag(tag) {}

bool StructureProcessorRule::test(const block::BlockState& input, const block::BlockState& location, std::mt19937& random) {
    return inputPredicate->test(input, random) &&
           locationPredicate->test(location, random);
}

} // namespace processor
} // namespace world::structure

