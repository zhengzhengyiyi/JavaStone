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

class OceanMonumentGenerator {
public:
    class Piece : public StructurePiece {
    public:
        Piece(std::shared_ptr<StructurePieceType> type, int i);
        Piece(std::shared_ptr<StructurePieceType> type, std::shared_ptr<CompoundTag> tag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override = 0;
    };

    class Base : public Piece {
    public:
        Base(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        Base(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };

    class CoreRoom : public Piece {
    public:
        CoreRoom(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        CoreRoom(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };

    class DoubleXRoom : public Piece {
    public:
        DoubleXRoom(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        DoubleXRoom(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };

    class DoubleXYRoom : public Piece {
    public:
        DoubleXYRoom(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        DoubleXYRoom(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };

    class DoubleYRoom : public Piece {
    public:
        DoubleYRoom(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        DoubleYRoom(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };

    class DoubleYZRoom : public Piece {
    public:
        DoubleYZRoom(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        DoubleYZRoom(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };

    class DoubleZRoom : public Piece {
    public:
        DoubleZRoom(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        DoubleZRoom(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };

    class Entry : public Piece {
    public:
        Entry(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        Entry(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };

    class Penthouse : public Piece {
    public:
        Penthouse(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        Penthouse(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };

    class SimpleRoom : public Piece {
    public:
        SimpleRoom(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        SimpleRoom(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };

    class SimpleRoomTop : public Piece {
    public:
        SimpleRoomTop(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        SimpleRoomTop(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };

    class WingRoom : public Piece {
    public:
        WingRoom(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction);
        WingRoom(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
    };
};

} // namespace world::structure
