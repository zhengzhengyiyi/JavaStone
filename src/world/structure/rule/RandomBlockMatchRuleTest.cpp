#include "world/structure/rule/RandomBlockMatchRuleTest.h"
#include "block/Block.h"
#include <random>

namespace world::structure {
namespace rule {

RandomBlockMatchRuleTest::RandomBlockMatchRuleTest(std::shared_ptr<block::Block> block, float probability)
    : block(block), probability(probability) {}

bool RandomBlockMatchRuleTest::test(const block::BlockState& state, std::mt19937& random) {
    std::uniform_real_distribution<float> dist(0.0f, 1.0f);
    return state.getBlock() == block && dist(random) < probability;
}

std::shared_ptr<RuleTestType> RandomBlockMatchRuleTest::getType() {
    return RuleTestTypes::RANDOM_BLOCK_MATCH;
}

} // namespace rule
} // namespace world::structure

