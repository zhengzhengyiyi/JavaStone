#include "world/structure/rule/TagMatchRuleTest.h"
#include "block/BlockState.h"
#include "block/Blocks.h"

namespace world::structure {
namespace rule {

TagMatchRuleTest::TagMatchRuleTest(const std::string& tagName, const std::unordered_set<std::string>& blockNames)
    : tagName(tagName), blockNames(blockNames) {}

bool TagMatchRuleTest::test(const block::BlockState& state, std::mt19937& random) {
    // Java TagMatchRuleTest: state.isIn(tag) — block-level membership,
    // so state variants of a tagged block all match.
    std::string name;
    if (const auto block = state.getBlock(); block && !block->getIdentifier().empty())
        name = block->getIdentifier();
    if (name.empty() && state.getRawId() > 0)
        name = block::Blocks::fromRawId(
                   static_cast<std::uint16_t>(state.getRawId())).name;
    return blockNames.count(name) != 0;
}

std::shared_ptr<RuleTestType> TagMatchRuleTest::getType() {
    return RuleTestTypes::TAG_MATCH;
}

} // namespace rule
} // namespace world::structure

