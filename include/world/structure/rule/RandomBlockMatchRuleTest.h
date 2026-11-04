#pragma once

#include "world/structure/rule/RuleTest.h"
#include "world/structure/rule/RuleTestType.h"
#include "block/Block.h"
#include "block/BlockState.h"

#include <memory>

namespace world::structure {
namespace rule {

class RandomBlockMatchRuleTest : public RuleTest {
private:
    std::shared_ptr<block::Block> block;
    float probability;

public:
    RandomBlockMatchRuleTest(std::shared_ptr<block::Block> block, float probability);

    bool test(const block::BlockState& state, std::mt19937& random) override;
    std::shared_ptr<RuleTestType> getType() override;
};

} // namespace rule
} // namespace world::structure
