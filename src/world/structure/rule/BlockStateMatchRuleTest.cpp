#include "world/structure/rule/BlockStateMatchRuleTest.h"

namespace world::structure {
namespace rule {

bool BlockStateMatchRuleTest::test(const block::BlockState& state, std::mt19937& random) {
    return state == blockState;
}

std::shared_ptr<RuleTestType> BlockStateMatchRuleTest::getType() {
    return RuleTestTypes::BLOCKSTATE_MATCH;
}

} // namespace rule
} // namespace world::structure

