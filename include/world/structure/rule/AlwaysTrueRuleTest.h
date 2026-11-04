#pragma once

#include "world/structure/rule/RuleTest.h"
#include "world/structure/rule/RuleTestType.h"

namespace world::structure {
namespace rule {

class AlwaysTrueRuleTest : public RuleTest {
public:
    static std::shared_ptr<AlwaysTrueRuleTest> INSTANCE;

    AlwaysTrueRuleTest() = default;

    bool test(const block::BlockState& state, std::mt19937& random) override;
    std::shared_ptr<RuleTestType> getType() override;
};

} // namespace rule
} // namespace world::structure
