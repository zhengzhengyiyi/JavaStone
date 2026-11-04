#pragma once

#include "world/structure/StructurePiece.h"
#include "world/structure/StructurePieceType.h"
#include "world/structure/StructurePlacementData.h"
#include "world/structure/processor/BlockIgnoreStructureProcessor.h"
#include "util/math/BlockPos.h"
#include "util/math/Box.h"
#include "util/BlockRotation.h"
#include "util/Identifier.h"

#include <vector>
#include <memory>
#include <random>

namespace world::structure {

class StructureManager;
class IWorld;

class EndCityGenerator {
private:
    static std::shared_ptr<StructurePlacementData> PLACEMENT_DATA;
    static std::shared_ptr<StructurePlacementData> IGNORE_AIR_PLACEMENT_DATA;

public:
    class Piece : public StructurePiece {
    public:
        std::shared_ptr<StructurePlacementData> placementData;

        Piece(std::shared_ptr<StructurePieceType> type, std::shared_ptr<CompoundTag> tag);
        Piece(std::shared_ptr<StructurePieceType> type, int i, std::shared_ptr<StructurePlacementData> placementData);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };

    static void initialize();
};

} // namespace world::structure
