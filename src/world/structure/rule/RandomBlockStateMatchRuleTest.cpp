#include "world/structure/rule/RandomBlockStateMatchRuleTest.h"
#include <random>

namespace world::structure {
namespace rule {

bool RandomBlockStateMatchRuleTest::test(const block::BlockState& state, std::mt19937& random) {
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    return state == blockState && dist(random) < probability;
}

std::shared_ptr<RuleTestType> RandomBlockStateMatchRuleTest::getType() {
    return RuleTestTypes::RANDOM_BLOCKSTATE_MATCH;
}

} // namespace rule
} // namespace world::structure

