#include "world/structure/PoolStructurePiece.h"
#include "world/structure/pool/JigsawJunction.h"
#include "world/structure/pool/StructurePoolElement.h"
#include "world/structure/StructureManager.h"

namespace world::structure {

PoolStructurePiece::PoolStructurePiece(std::shared_ptr<StructurePieceType> type, StructureManager* structureManager,
                                     std::shared_ptr<pool::StructurePoolElement> poolElement, const Math::BlockPos& pos,
                                     int groundLevelDelta, util::BlockRotation rotation, const Math::BlockBox& blockBox)
    : StructurePiece(type, groundLevelDelta), poolElement(poolElement) {
    this->boundingBox = blockBox;
    this->setOrientation(std::make_shared<Math::Direction>(Math::Direction::NORTH));
}

PoolStructurePiece::PoolStructurePiece(std::shared_ptr<StructurePieceType> type, StructureManager* structureManager,
                                     std::shared_ptr<CompoundTag> compoundTag)
    : StructurePiece(type, 0) {
    // TODO: Load from NBT
}

void PoolStructurePiece::addJunction(std::shared_ptr<pool::JigsawJunction> junction) {
    junctions.push_back(junction);
}

int PoolStructurePiece::getGroundLevelDelta() const {
    return poolElement->method_19308();
}

bool PoolStructurePiece::generate(IWorld* var1, Random* var2, const Math::BlockBox& var3, const util::math::ChunkPos& var4) {
    // TODO: Implement generation using pool element
    return false;
}

void PoolStructurePiece::toNbt(std::shared_ptr<CompoundTag> var1) {
    // TODO: Implement NBT saving
}

} // namespace world::structure
