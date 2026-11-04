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

void initialize() {}

} // namespace StructureProcessorTypes
} // namespace processor
} // namespace world::structure