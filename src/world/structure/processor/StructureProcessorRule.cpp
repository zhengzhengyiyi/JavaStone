#include "world/structure/processor/StructureProcessorRule.h"

namespace world::structure {
namespace processor {

StructureProcessorRule::StructureProcessorRule(
    std::shared_ptr<rule::RuleTest> inputPredicate,
    std::shared_ptr<rule::RuleTest> locationPredicate,
    std::shared_ptr<rule::PosRuleTest> positionPredicate,
    const block::BlockState& outputState,
    std::shared_ptr<nbt::CompoundTag> tag)
    : inputPredicate(inputPredicate), locationPredicate(locationPredicate),
      positionPredicate(positionPredicate), outputState(outputState),
      tag(tag) {}

bool StructureProcessorRule::test(
    const block::BlockState& input, const block::BlockState& location,
    const Math::BlockPos& pos, const Math::BlockPos& pos2,
    const Math::BlockPos& pos3, std::mt19937& random) {
    return inputPredicate->test(input, random) &&
           locationPredicate->test(location, random) &&
           positionPredicate->test(pos, pos2, pos3, random);
}

} // namespace processor
} // namespace world::structure
