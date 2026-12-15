#include "world/structure/rule/PosRuleTestType.h"

namespace world::structure {
namespace rule {
namespace PosRuleTestTypes {

std::shared_ptr<PosRuleTestType> ALWAYS_TRUE =
    std::make_shared<PosRuleTestType>("always_true", [] { return nullptr; });
std::shared_ptr<PosRuleTestType> LINEAR_POS =
    std::make_shared<PosRuleTestType>("linear_pos", [] { return nullptr; });
std::shared_ptr<PosRuleTestType> AXIS_ALIGNED_LINEAR_POS =
    std::make_shared<PosRuleTestType>("axis_aligned_linear_pos",
                                      [] { return nullptr; });

void initialize() {}

} // namespace PosRuleTestTypes
} // namespace rule
} // namespace world::structure
