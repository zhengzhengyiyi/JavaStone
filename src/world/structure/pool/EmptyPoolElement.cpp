#include "world/structure/pool/EmptyPoolElement.h"
#include "world/structure/StructureManager.h"
#include "world/structure/pool/StructurePoolElementType.h"

namespace world::structure {
namespace pool {

EmptyPoolElement::EmptyPoolElement() : StructurePoolElement(std::make_shared<StructurePool::Projection>(StructurePool::Projection::RIGID)) {}

std::vector<StructureBlockInfo> EmptyPoolElement::getStructureBlockInfos(StructureManager* structureManager,
                                                                         const Math::BlockPos& pos,
                                                                         util::BlockRotation rotation,
                                                                         std::mt19937& random) {
    return {};
}

Math::BlockBox EmptyPoolElement::getBoundingBox(StructureManager* structureManager,
                                                const Math::BlockPos& pos,
                                                util::BlockRotation rotation) {
    auto box = Math::BlockBox();
    box.minX = pos.getX();
    box.minY = pos.getY();
    box.minZ = pos.getZ();
    box.maxX = pos.getX();
    box.maxY = pos.getY();
    box.maxZ = pos.getZ();
    return box;
}

bool EmptyPoolElement::generate(StructureManager* structureManager, IWorld* world, const Math::BlockPos& pos,
                                util::BlockRotation rotation, const Math::BlockBox& boundingBox, std::mt19937& random) {
    return false;
}

std::shared_ptr<StructurePoolElementType> EmptyPoolElement::getType() {
    return StructurePoolElementTypes::EMPTY_POOL_ELEMENT;
}

} // namespace pool
} // namespace world::structure

