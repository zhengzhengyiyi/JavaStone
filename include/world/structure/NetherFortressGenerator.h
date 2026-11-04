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

class NetherFortressGenerator {
public:
    class Piece : public StructurePiece {
    public:
        Piece(std::shared_ptr<StructurePieceType> type, int i);
        Piece(std::shared_ptr<StructurePieceType> type, std::shared_ptr<CompoundTag> tag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override = 0;
    };

    class Bridge : public Piece {
    public:
        Bridge(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        Bridge(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static std::shared_ptr<Bridge> method_14798(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                   std::mt19937* random, int i, int j, int k,
                                                   std::shared_ptr<Math::Direction> direction, int l);
    };

    class BridgeCrossing : public Piece {
    public:
        BridgeCrossing(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        BridgeCrossing(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static std::shared_ptr<BridgeCrossing> method_14796(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                           int i, int j, int k,
                                                           std::shared_ptr<Math::Direction> direction, int l);
    };

    class BridgeEnd : public Piece {
    public:
        BridgeEnd(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        BridgeEnd(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };

    class BridgeStairs : public Piece {
    public:
        BridgeStairs(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        BridgeStairs(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        static std::shared_ptr<BridgeStairs> method_14818(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                          int i, int j, int k, int l,
                                                          std::shared_ptr<Math::Direction> direction);
    };

    class CorridorStairs : public Piece {
    public:
        CorridorStairs(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        CorridorStairs(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static std::shared_ptr<CorridorStairs> method_14799(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                           int i, int j, int k,
                                                           std::shared_ptr<Math::Direction> direction, int l);
    };

    class CorridorBalcony : public Piece {
    public:
        CorridorBalcony(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        CorridorBalcony(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static std::shared_ptr<CorridorBalcony> method_14800(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                           int i, int j, int k,
                                                           std::shared_ptr<Math::Direction> direction, int l);
    };

    class CorridorExit : public Piece {
    public:
        CorridorExit(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        CorridorExit(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static std::shared_ptr<CorridorExit> method_14801(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                         std::mt19937* random, int i, int j, int k,
                                                         std::shared_ptr<Math::Direction> direction, int l);
    };

    class CorridorCrossing : public Piece {
    public:
        CorridorCrossing(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        CorridorCrossing(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static std::shared_ptr<CorridorCrossing> method_14802(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                             int i, int j, int k,
                                                             std::shared_ptr<Math::Direction> direction, int l);
    };

    class CorridorLeftTurn : public Piece {
    public:
        CorridorLeftTurn(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        CorridorLeftTurn(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static std::shared_ptr<CorridorLeftTurn> method_14803(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                             std::mt19937* random, int i, int j, int k,
                                                             std::shared_ptr<Math::Direction> direction, int l);
    };

    class CorridorRightTurn : public Piece {
    public:
        CorridorRightTurn(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        CorridorRightTurn(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static std::shared_ptr<CorridorRightTurn> method_14805(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                              std::mt19937* random, int i, int j, int k,
                                                              std::shared_ptr<Math::Direction> direction, int l);
    };

    class SmallCorridor : public Piece {
    public:
        SmallCorridor(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        SmallCorridor(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static std::shared_ptr<SmallCorridor> method_14804(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                          int i, int j, int k,
                                                          std::shared_ptr<Math::Direction> direction, int l);
    };

    class CorridorNetherWartsRoom : public Piece {
    public:
        CorridorNetherWartsRoom(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        CorridorNetherWartsRoom(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static std::shared_ptr<CorridorNetherWartsRoom> method_14806(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                                     int i, int j, int k,
                                                                     std::shared_ptr<Math::Direction> direction, int l);
    };

    class BridgePlatform : public Piece {
    public:
        BridgePlatform(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        BridgePlatform(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static std::shared_ptr<BridgePlatform> method_14807(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                           int i, int j, int k, int l,
                                                           std::shared_ptr<Math::Direction> direction);
    };

    class BridgeSmallCrossing : public Piece {
    public:
        BridgeSmallCrossing(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        BridgeSmallCrossing(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static std::shared_ptr<BridgeSmallCrossing> method_14817(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                                int i, int j, int k,
                                                                std::shared_ptr<Math::Direction> direction, int l);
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
};

} // namespace world::structure
