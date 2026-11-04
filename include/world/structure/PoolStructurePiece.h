#pragma once

#include "world/structure/StructurePiece.h"
#include "world/structure/pool/StructurePoolElement.h"
#include "world/structure/pool/StructurePool.h"
#include "world/structure/pool/JigsawJunction.h"
#include "util/math/BlockPos.h"
#include "util/math/Box.h"
#include "util/BlockRotation.h"

#include <vector>
#include <memory>
#include <random>

namespace world::structure {

class StructureManager;
class IWorld;

class PoolStructurePiece : public StructurePiece {
private:
    std::shared_ptr<pool::StructurePoolElement> poolElement;
    std::vector<std::shared_ptr<pool::JigsawJunction>> junctions;

public:
    PoolStructurePiece(std::shared_ptr<StructurePieceType> type, StructureManager* structureManager,
                      std::shared_ptr<pool::StructurePoolElement> poolElement, const Math::BlockPos& pos,
                      int groundLevelDelta, util::BlockRotation rotation, const Math::BlockBox& blockBox);
    PoolStructurePiece(std::shared_ptr<StructurePieceType> type, StructureManager* structureManager,
                      std::shared_ptr<CompoundTag> compoundTag);

    std::shared_ptr<pool::StructurePoolElement> getPoolElement() const { return poolElement; }
    void addJunction(std::shared_ptr<pool::JigsawJunction> junction);
    const std::vector<std::shared_ptr<pool::JigsawJunction>>& getJunctions() const { return junctions; }
    int getGroundLevelDelta() const;

    bool generate(IWorld* var1, Random* var2, const Math::BlockBox& var3, const util::math::ChunkPos& var4) override;
    void toNbt(std::shared_ptr<CompoundTag> var1) override;
};

} // namespace world::structure

