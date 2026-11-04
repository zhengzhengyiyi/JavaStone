#pragma once

#include "world/structure/rule/RuleTest.h"
#include "world/structure/rule/RuleTestType.h"
#include "block/BlockState.h"

namespace world::structure {
namespace rule {

class RandomBlockStateMatchRuleTest : public RuleTest {
private:
    block::BlockState blockState;
    float probability;

public:
    RandomBlockStateMatchRuleTest(const block::BlockState& blockState, float probability);

    bool test(const block::BlockState& state, std::mt19937& random) override;
    std::shared_ptr<RuleTestType> getType() override;
};

} // namespace rule
} // namespace world::structure
