#include "world/structure/rule/RuleTestType.h"

namespace world::structure {
namespace rule {
namespace RuleTestTypes {

std::shared_ptr<RuleTestType> ALWAYS_TRUE =
    std::make_shared<RuleTestType>("always_true", [] { return nullptr; });
std::shared_ptr<RuleTestType> BLOCK_MATCH =
    std::make_shared<RuleTestType>("block_match", [] { return nullptr; });
std::shared_ptr<RuleTestType> BLOCKSTATE_MATCH =
    std::make_shared<RuleTestType>("blockstate_match", [] { return nullptr; });
std::shared_ptr<RuleTestType> TAG_MATCH =
    std::make_shared<RuleTestType>("tag_match", [] { return nullptr; });
std::shared_ptr<RuleTestType> RANDOM_BLOCK_MATCH =
    std::make_shared<RuleTestType>("random_block_match", [] { return nullptr; });
std::shared_ptr<RuleTestType> RANDOM_BLOCKSTATE_MATCH =
    std::make_shared<RuleTestType>("random_blockstate_match", [] { return nullptr; });

void initialize() {}

} // namespace RuleTestTypes
} // namespace rule
} // namespace world::structure