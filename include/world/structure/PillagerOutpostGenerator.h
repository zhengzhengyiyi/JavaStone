#pragma once

#include "world/structure/StructurePiece.h"
#include "world/structure/StructurePieceType.h"
#include "util/math/BlockPos.h"
#include "util/math/Box.h"

#include <vector>
#include <memory>
#include <random>

namespace world::structure {

class StructureManager;
class IWorld;

class PillagerOutpostGenerator {
public:
    class Piece : public StructurePiece {
    public:
        Piece(std::shared_ptr<StructurePieceType> type, int i);
        Piece(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };
};

} // namespace world::structure
