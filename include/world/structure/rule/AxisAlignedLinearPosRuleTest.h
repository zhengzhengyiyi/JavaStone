#pragma once

#include "world/structure/rule/PosRuleTest.h"
#include "world/structure/rule/PosRuleTestType.h"

#include <memory>

namespace world::structure {
namespace rule {

// Java Direction.Axis subset needed by AxisAlignedLinearPosRuleTest.
enum class Axis { X, Y, Z };

// Java AxisAlignedLinearPosRuleTest: like LinearPosRuleTest but the
// distance is measured along a single axis only.
class AxisAlignedLinearPosRuleTest final : public PosRuleTest {
private:
    float minChance;
    float maxChance;
    int minDistance;
    int maxDistance;
    Axis axis;

public:
    AxisAlignedLinearPosRuleTest(float minChance, float maxChance,
                                 int minDistance, int maxDistance, Axis axis);

    bool test(const Math::BlockPos& pos, const Math::BlockPos& pos2,
              const Math::BlockPos& pos3, std::mt19937& random) override;
    std::shared_ptr<PosRuleTestType> getType() override {
        return PosRuleTestTypes::AXIS_ALIGNED_LINEAR_POS;
    }
};

} // namespace rule
} // namespace world::structure
