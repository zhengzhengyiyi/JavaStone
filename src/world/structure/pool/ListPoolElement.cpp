#include "world/structure/pool/ListPoolElement.h"
#include "world/structure/StructureManager.h"
#include "world/structure/pool/StructurePoolElementType.h"

namespace world::structure {
namespace pool {

ListPoolElement::ListPoolElement(const std::vector<std::shared_ptr<StructurePoolElement>>& elements,
                                 StructurePool::Projection projection)
    : StructurePoolElement(std::make_shared<StructurePool::Projection>(projection)), elements(elements) {
}

std::vector<StructureBlockInfo> ListPoolElement::getStructureBlockInfos(StructureManager* structureManager,
                                                                       const Math::BlockPos& pos,
                                                                       util::BlockRotation rotation,
                                                                       std::mt19937& random) {
    std::vector<StructureBlockInfo> allBlocks;
    for (const auto& element : elements) {
        auto blocks = element->getStructureBlockInfos(structureManager, pos, rotation, random);
        allBlocks.insert(allBlocks.end(), blocks.begin(), blocks.end());
    }
    return allBlocks;
}

Math::BlockBox ListPoolElement::getBoundingBox(StructureManager* structureManager,
                                                const Math::BlockPos& pos,
                                                util::BlockRotation rotation) {
    auto result = Math::BlockBox();
    result.minX = pos.getX();
    result.minY = pos.getY();
    result.minZ = pos.getZ();
    result.maxX = pos.getX();
    result.maxY = pos.getY();
    result.maxZ = pos.getZ();
    for (const auto& element : elements) {
        auto box = element->getBoundingBox(structureManager, pos, rotation);
        if (box.minX < result.minX) result.minX = box.minX;
        if (box.minY < result.minY) result.minY = box.minY;
        if (box.minZ < result.minZ) result.minZ = box.minZ;
        if (box.maxX > result.maxX) result.maxX = box.maxX;
        if (box.maxY > result.maxY) result.maxY = box.maxY;
        if (box.maxZ > result.maxZ) result.maxZ = box.maxZ;
    }
    return result;
}

bool ListPoolElement::generate(StructureManager* structureManager, IWorld* world, const Math::BlockPos& pos,
                                util::BlockRotation rotation, const Math::BlockBox& boundingBox, std::mt19937& random) {
    for (const auto& element : elements) {
        element->generate(structureManager, world, pos, rotation, boundingBox, random);
    }
    return true;
}

std::shared_ptr<StructurePoolElementType> ListPoolElement::getType() {
    return StructurePoolElementTypes::LIST_POOL_ELEMENT;
}

} // namespace pool
} // namespace world::structure

