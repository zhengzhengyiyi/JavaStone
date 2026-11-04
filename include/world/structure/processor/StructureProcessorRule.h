#pragma once

#include "block/BlockState.h"
// #include "nbt/CompoundTag.h"
#include "world/structure/rule/RuleTest.h"

#include <memory>
#include <random>

namespace world::structure {
namespace processor {

// Placeholder for CompoundTag
class CompoundTag {
public:
    CompoundTag() = default;
};

class StructureProcessorRule {
private:
    std::shared_ptr<rule::RuleTest> inputPredicate;
    std::shared_ptr<rule::RuleTest> locationPredicate;
    block::BlockState outputState;
    std::shared_ptr<CompoundTag> tag;

public:
    StructureProcessorRule(std::shared_ptr<rule::RuleTest> inputPredicate,
                          std::shared_ptr<rule::RuleTest> locationPredicate,
                          const block::BlockState& outputState,
                          std::shared_ptr<CompoundTag> tag = nullptr);

    bool test(const block::BlockState& input, const block::BlockState& location, std::mt19937& random);
    block::BlockState getOutputState() const { return outputState; }
    std::shared_ptr<CompoundTag> getTag() const { return tag; }
};

} // namespace processor
} // namespace world::structure
