#pragma once

#include "world/structure/rule/RuleTest.h"
#include "world/structure/rule/RuleTestType.h"
#include "block/BlockState.h"

namespace world::structure {
namespace rule {

class BlockStateMatchRuleTest : public RuleTest {
private:
    block::BlockState blockState;

public:
    explicit BlockStateMatchRuleTest(const block::BlockState& blockState);

    bool test(const block::BlockState& state, std::mt19937& random) override;
    std::shared_ptr<RuleTestType> getType() override;
};

} // namespace rule
} // namespace world::structure
