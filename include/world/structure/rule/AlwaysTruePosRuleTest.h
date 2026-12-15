#pragma once

#include "world/structure/rule/PosRuleTest.h"
#include "world/structure/rule/PosRuleTestType.h"

namespace world::structure {
namespace rule {

// Java AlwaysTruePosRuleTest: matches every position.
class AlwaysTruePosRuleTest final : public PosRuleTest {
public:
    static std::shared_ptr<AlwaysTruePosRuleTest> INSTANCE;

    bool test(const Math::BlockPos& pos, const Math::BlockPos& pos2,
              const Math::BlockPos& pos3, std::mt19937& random) override {
        return true;
    }
    std::shared_ptr<PosRuleTestType> getType() override {
        return PosRuleTestTypes::ALWAYS_TRUE;
    }
};

} // namespace rule
} // namespace world::structure
