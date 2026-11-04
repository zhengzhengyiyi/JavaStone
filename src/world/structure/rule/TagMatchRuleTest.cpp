#include "world/structure/rule/TagMatchRuleTest.h"
#include "block/BlockState.h"
#include "block/Blocks.h"

namespace world::structure {
namespace rule {

TagMatchRuleTest::TagMatchRuleTest(const std::string& tagName, const std::unordered_set<std::string>& blockNames)
    : tagName(tagName), blockNames(blockNames) {}

bool TagMatchRuleTest::test(const block::BlockState& state, std::mt19937& random) {
    // Check if the block's name is in the tag's block names
    // This is a simplified implementation - in full Minecraft, this would use the Tag registry
    // For now, we'll just check if any of the block names match the block's rawId
    // Since we don't have a way to get the block name from BlockState, we'll return false for now
    // TODO: Implement proper tag matching when Block->toString() is available
    (void)state;
    (void)random;
    return false;
}

std::shared_ptr<RuleTestType> TagMatchRuleTest::getType() {
    return RuleTestTypes::TAG_MATCH;
}

} // namespace rule
} // namespace world::structure

