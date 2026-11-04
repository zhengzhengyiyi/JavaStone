#include "world/structure/pool/StructurePoolElementType.h"

namespace world::structure {
namespace pool {
namespace StructurePoolElementTypes {

std::shared_ptr<StructurePoolElementType> SINGLE_POOL_ELEMENT =
    std::make_shared<StructurePoolElementType>("single_pool_element", [] { return nullptr; });
std::shared_ptr<StructurePoolElementType> LIST_POOL_ELEMENT =
    std::make_shared<StructurePoolElementType>("list_pool_element", [] { return nullptr; });
std::shared_ptr<StructurePoolElementType> FEATURE_POOL_ELEMENT =
    std::make_shared<StructurePoolElementType>("feature_pool_element", [] { return nullptr; });
std::shared_ptr<StructurePoolElementType> EMPTY_POOL_ELEMENT =
    std::make_shared<StructurePoolElementType>("empty_pool_element", [] { return nullptr; });

void initialize() {}

} // namespace StructurePoolElementTypes
} // namespace pool
} // namespace world::structure