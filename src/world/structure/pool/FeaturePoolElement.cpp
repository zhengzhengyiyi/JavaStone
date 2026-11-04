#include "world/structure/pool/FeaturePoolElement.h"
#include "world/structure/StructureManager.h"
#include "world/structure/pool/StructurePoolElementType.h"

namespace world::structure {
namespace pool {

FeaturePoolElement::FeaturePoolElement(std::shared_ptr<ConfiguredFeature> configuredFeature, StructurePool::Projection projection)
    : StructurePoolElement(std::make_shared<StructurePool::Projection>(projection)), feature(configuredFeature) {
}

std::vector<StructureBlockInfo> FeaturePoolElement::getStructureBlockInfos(StructureManager* structureManager,
                                                                          const Math::BlockPos& pos,
                                                                          util::BlockRotation rotation,
                                                                          std::mt19937& random) {
    // TODO: Generate feature blocks
    return {};
}

Math::BlockBox FeaturePoolElement::getBoundingBox(StructureManager* structureManager,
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

bool FeaturePoolElement::generate(StructureManager* structureManager, IWorld* world, const Math::BlockPos& pos,
                                   util::BlockRotation rotation, const Math::BlockBox& boundingBox, std::mt19937& random) {
    // TODO: Generate feature
    return false;
}

std::shared_ptr<StructurePoolElementType> FeaturePoolElement::getType() {
    return StructurePoolElementTypes::FEATURE_POOL_ELEMENT;
}

} // namespace pool
} // namespace world::structure

