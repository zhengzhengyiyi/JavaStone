#include "world/structure/rule/BlockMatchRuleTest.h"
#include "block/Block.h"

namespace world::structure {
namespace rule {

BlockMatchRuleTest::BlockMatchRuleTest(std::shared_ptr<block::Block> block) : block(block) {}

bool BlockMatchRuleTest::test(const block::BlockState& state, std::mt19937& random) {
    return state.getBlock() == block;
}

std::shared_ptr<RuleTestType> BlockMatchRuleTest::getType() {
    return RuleTestTypes::BLOCK_MATCH;
}

} // namespace rule
} // namespace world::structure

