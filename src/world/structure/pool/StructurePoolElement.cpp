#include "world/structure/pool/StructurePoolElement.h"

#include <stdexcept>

namespace world::structure {
namespace pool {

StructurePoolElement::StructurePoolElement(std::shared_ptr<StructurePool::Projection> projection)
    : projection(std::move(projection)) {}

void StructurePoolElement::method_16756(IWorld*, const StructureBlockInfo&, const Math::BlockPos&,
                                        util::BlockRotation, std::mt19937&, const Math::BlockBox&) {}

std::shared_ptr<StructurePoolElement> StructurePoolElement::setProjection(
    std::shared_ptr<StructurePool::Projection> projection) {
    this->projection = std::move(projection);
    return shared_from_this();
}

std::shared_ptr<StructurePool::Projection> StructurePoolElement::getProjection() const {
    if (!projection) {
        throw std::logic_error("Structure pool element projection is not set");
    }
    return projection;
}

} // namespace pool
} // namespace world::structure#include "world/structure/pool/StructurePoolElement.h"

namespace world::structure {
namespace pool {

// StructurePoolElement is an abstract class, no implementation needed

} // namespace pool
} // namespace world::structure
