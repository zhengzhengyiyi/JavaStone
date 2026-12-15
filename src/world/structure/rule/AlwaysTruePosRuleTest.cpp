#include "world/structure/rule/AlwaysTruePosRuleTest.h"

namespace world::structure {
namespace rule {

std::shared_ptr<AlwaysTruePosRuleTest> AlwaysTruePosRuleTest::INSTANCE =
    std::make_shared<AlwaysTruePosRuleTest>();

} // namespace rule
} // namespace world::structure
