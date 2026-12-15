#include "world/structure/processor/StructureProcessorType.h"

namespace world::structure {
namespace processor {
namespace StructureProcessorTypes {

std::shared_ptr<StructureProcessorType> BLOCK_IGNORE =
    std::make_shared<StructureProcessorType>("block_ignore", [] { return nullptr; });
std::shared_ptr<StructureProcessorType> BLOCK_ROT =
    std::make_shared<StructureProcessorType>("block_rot", [] { return nullptr; });
std::shared_ptr<StructureProcessorType> GRAVITY =
    std::make_shared<StructureProcessorType>("gravity", [] { return nullptr; });
std::shared_ptr<StructureProcessorType> JIGSAW_REPLACEMENT =
    std::make_shared<StructureProcessorType>("jigsaw_replacement", [] { return nullptr; });
std::shared_ptr<StructureProcessorType> RULE =
    std::make_shared<StructureProcessorType>("rule", [] { return nullptr; });
std::shared_ptr<StructureProcessorType> NOP =
    std::make_shared<StructureProcessorType>("nop", [] { return nullptr; });
std::shared_ptr<StructureProcessorType> BLOCK_AGE =
    std::make_shared<StructureProcessorType>("block_age", [] { return nullptr; });
std::shared_ptr<StructureProcessorType> BLACKSTONE_REPLACE =
    std::make_shared<StructureProcessorType>("blackstone_replace", [] { return nullptr; });
std::shared_ptr<StructureProcessorType> LAVA_SUBMERGED_BLOCK =
    std::make_shared<StructureProcessorType>("lava_submerged_block", [] { return nullptr; });

void initialize() {}

} // namespace StructureProcessorTypes
} // namespace processor
} // namespace world::structure