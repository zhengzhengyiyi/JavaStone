#pragma once

#include "world/structure/rule/RuleTest.h"
#include "world/structure/rule/RuleTestType.h"
#include "block/Block.h"

#include <memory>
#include <string>
#include <unordered_set>

namespace world::structure {
namespace rule {

class TagMatchRuleTest : public RuleTest {
private:
    std::string tagName;
    std::unordered_set<std::string> blockNames;

public:
    explicit TagMatchRuleTest(const std::string& tagName, const std::unordered_set<std::string>& blockNames);

    bool test(const block::BlockState& state, std::mt19937& random) override;
    std::shared_ptr<RuleTestType> getType() override;
};

} // namespace rule
} // namespace world::structure
