#pragma once

#include "world/structure/rule/PosRuleTest.h"
#include "world/structure/rule/PosRuleTestType.h"

#include <memory>

namespace world::structure {
namespace rule {

// Java LinearPosRuleTest: chance lerps linearly between minChance and
// maxChance over the Manhattan distance range [minDistance, maxDistance).
class LinearPosRuleTest final : public PosRuleTest {
private:
    float minChance;
    float maxChance;
    int minDistance;
    int maxDistance;

public:
    LinearPosRuleTest(float minChance, float maxChance,
                      int minDistance, int maxDistance);

    bool test(const Math::BlockPos& pos, const Math::BlockPos& pos2,
              const Math::BlockPos& pos3, std::mt19937& random) override;
    std::shared_ptr<PosRuleTestType> getType() override {
        return PosRuleTestTypes::LINEAR_POS;
    }
};

} // namespace rule
} // namespace world::structure
