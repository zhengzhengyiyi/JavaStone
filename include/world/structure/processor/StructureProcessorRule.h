#pragma once

#include "block/BlockState.h"
#include "nbt/CompoundTag.h"
#include "world/structure/rule/RuleTest.h"
#include "world/structure/rule/PosRuleTest.h"
#include "world/structure/rule/AlwaysTruePosRuleTest.h"
#include "util/math/BlockPos.h"

#include <memory>
#include <random>

namespace world::structure {
namespace processor {

// Mirrors Java's StructureProcessorRule: input/location block predicates
// plus a position predicate over (template pos, world pos, anchor pos).
class StructureProcessorRule {
private:
    std::shared_ptr<rule::RuleTest> inputPredicate;
    std::shared_ptr<rule::RuleTest> locationPredicate;
    std::shared_ptr<rule::PosRuleTest> positionPredicate;
    block::BlockState outputState;
    std::shared_ptr<nbt::CompoundTag> tag;

public:
    // Java: (input, location, output) — AlwaysTruePosRuleTest position
    // predicate, no output NBT.
    StructureProcessorRule(std::shared_ptr<rule::RuleTest> inputPredicate,
                           std::shared_ptr<rule::RuleTest> locationPredicate,
                           const block::BlockState& outputState)
        : StructureProcessorRule(inputPredicate, locationPredicate,
                                 rule::AlwaysTruePosRuleTest::INSTANCE,
                                 outputState, nullptr) {}

    StructureProcessorRule(std::shared_ptr<rule::RuleTest> inputPredicate,
                           std::shared_ptr<rule::RuleTest> locationPredicate,
                           std::shared_ptr<rule::PosRuleTest> positionPredicate,
                           const block::BlockState& outputState)
        : StructureProcessorRule(inputPredicate, locationPredicate,
                                 positionPredicate, outputState, nullptr) {}

    StructureProcessorRule(std::shared_ptr<rule::RuleTest> inputPredicate,
                           std::shared_ptr<rule::RuleTest> locationPredicate,
                           std::shared_ptr<rule::PosRuleTest> positionPredicate,
                           const block::BlockState& outputState,
                           std::shared_ptr<nbt::CompoundTag> tag);

    bool test(const block::BlockState& input, const block::BlockState& location,
              const Math::BlockPos& pos, const Math::BlockPos& pos2,
              const Math::BlockPos& pos3, std::mt19937& random);
    block::BlockState getOutputState() const { return outputState; }
    std::shared_ptr<nbt::CompoundTag> getTag() const { return tag; }
};

} // namespace processor
} // namespace world::structure
