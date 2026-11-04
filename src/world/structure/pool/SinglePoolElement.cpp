#include "world/structure/pool/SinglePoolElement.h"
#include "world/structure/StructureManager.h"
#include "world/structure/Structure.h"
#include "world/structure/JigsawData.h"
#include "util/Identifier.h"
#include "world/structure/pool/StructurePoolElementType.h"
#include "nbt/NbtIo.h"

namespace world::structure {
namespace pool {

SinglePoolElement::SinglePoolElement(const std::string& location, StructurePool::Projection projection)
    : StructurePoolElement(std::make_shared<StructurePool::Projection>(projection)),
      location(util::Identifier::of(location)), processors({}) {
}

SinglePoolElement::SinglePoolElement(const std::string& location, const std::vector<std::shared_ptr<processor::StructureProcessor>>& processors,
                                     StructurePool::Projection projection)
    : StructurePoolElement(std::make_shared<StructurePool::Projection>(projection)),
      location(util::Identifier::of(location)), processors(processors) {
}

std::vector<StructureBlockInfo> SinglePoolElement::getStructureBlockInfos(StructureManager* structureManager,
                                                                       const Math::BlockPos& pos,
                                                                       util::BlockRotation rotation,
                                                                       std::mt19937& random) {
    // Load the structure from NBT file
    auto structure = structureManager->getStructure(location->toString());
    if (!structure) {
        return {};
    }

    std::vector<StructureBlockInfo> blockInfos;
    
    // Convert structure blocks to block infos
    for (const auto& layer : structure->blocks) {
        for (const auto& block : layer) {
            // Apply rotation if needed
            Math::BlockPos rotatedPos = block.pos;
            if (rotation != util::BlockRotation::NONE) {
                // TODO: Apply rotation to position
            }
            
            // Apply processors
            StructureBlockInfo processedInfo = block;
            for (const auto& processor : processors) {
                // TODO: Apply processor transformation
                (void)processor;
            }
            
            blockInfos.push_back(processedInfo);
        }
    }
    
    return blockInfos;
}

Math::BlockBox SinglePoolElement::getBoundingBox(StructureManager* structureManager,
                                                 const Math::BlockPos& pos,
                                                 util::BlockRotation rotation) {
    auto structure = structureManager->getStructure(location->toString());
    if (!structure) {
        Math::BlockBox box;
        box.minX = pos.getX();
        box.minY = pos.getY();
        box.minZ = pos.getZ();
        box.maxX = pos.getX();
        box.maxY = pos.getY();
        box.maxZ = pos.getZ();
        return box;
    }
    
    // Return structure's bounding box offset by position
    // TODO: Apply rotation to bounding box
    Math::BlockBox box;
    box.minX = structure->boundingBox.minX + pos.getX();
    box.minY = structure->boundingBox.minY + pos.getY();
    box.minZ = structure->boundingBox.minZ + pos.getZ();
    box.maxX = structure->boundingBox.maxX + pos.getX();
    box.maxY = structure->boundingBox.maxY + pos.getY();
    box.maxZ = structure->boundingBox.maxZ + pos.getZ();
    return box;
}

bool SinglePoolElement::generate(StructureManager* structureManager, IWorld* world, const Math::BlockPos& pos,
                                  util::BlockRotation rotation, const Math::BlockBox& boundingBox, std::mt19937& random) {
    // Get block infos
    auto blockInfos = getStructureBlockInfos(structureManager, pos, rotation, random);
    
    // Place blocks in world
    for (const auto& blockInfo : blockInfos) {
        // TODO: Place block in world
        (void)world;
        (void)blockInfo;
    }
    
    return true;
}

std::shared_ptr<StructurePoolElementType> SinglePoolElement::getType() {
    return StructurePoolElementTypes::SINGLE_POOL_ELEMENT;
}

} // namespace pool
} // namespace world::structure
