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

class StrongholdGenerator {
public:
    class Piece : public StructurePiece {
    public:
        Piece(std::shared_ptr<StructurePieceType> type, int i);
        Piece(std::shared_ptr<StructurePieceType> type, std::shared_ptr<CompoundTag> tag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override = 0;
    };

    class ChestCorridor : public Piece {
    public:
        ChestCorridor(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        ChestCorridor(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };

    class SmallCorridor : public Piece {
    public:
        SmallCorridor(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        SmallCorridor(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };

    class FiveWayCrossing : public Piece {
    public:
        FiveWayCrossing(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        FiveWayCrossing(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };

    class LeftTurn : public Piece {
    public:
        LeftTurn(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        LeftTurn(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };

    class Library : public Piece {
    public:
        Library(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        Library(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };

    class PortalRoom : public Piece {
    public:
        PortalRoom(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        PortalRoom(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };

    class PrisonHall : public Piece {
    public:
        PrisonHall(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        PrisonHall(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };

    class RightTurn : public Piece {
    public:
        RightTurn(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        RightTurn(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };

    class SquareRoom : public Piece {
    public:
        SquareRoom(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        SquareRoom(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };

    class SpiralStaircase : public Piece {
    public:
        SpiralStaircase(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        SpiralStaircase(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };

    class Start : public Piece {
    public:
        Start(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        Start(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };

    class Corridor : public Piece {
    public:
        Corridor(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        Corridor(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };

    class Stairs : public Piece {
    public:
        Stairs(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        Stairs(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };
};

} // namespace world::structure
