#include "world/structure/rule/AlwaysTrueRuleTest.h"

namespace world::structure {
namespace rule {

std::shared_ptr<AlwaysTrueRuleTest> AlwaysTrueRuleTest::INSTANCE = std::make_shared<AlwaysTrueRuleTest>();

bool AlwaysTrueRuleTest::test(const block::BlockState& state, std::mt19937& random) {
    return true;
}

std::shared_ptr<RuleTestType> AlwaysTrueRuleTest::getType() {
    return RuleTestTypes::ALWAYS_TRUE;
}

} // namespace rule
} // namespace world::structure

