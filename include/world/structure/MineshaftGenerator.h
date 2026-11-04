#pragma once

#include "world/structure/StructurePiece.h"
#include "world/structure/StructurePieceType.h"
#include "util/math/BlockPos.h"
#include "util/math/Box.h"
#include "util/Identifier.h"

#include <vector>
#include <memory>
#include <random>

namespace world::structure {

class StructureManager;
class IWorld;
class MineshaftFeature;

class MineshaftGenerator {
public:
    enum class Type {
        NORMAL,
        MESAL
    };

    class MineshaftPart : public StructurePiece {
    protected:
        MineshaftGenerator::Type mineshaftType;

    public:
        MineshaftPart(std::shared_ptr<StructurePieceType> type, int i, MineshaftGenerator::Type type2);
        MineshaftPart(std::shared_ptr<StructurePieceType> type, std::shared_ptr<CompoundTag> tag);
    };

    class MineshaftCorridor : public MineshaftPart {
    public:
        MineshaftCorridor(int i, std::mt19937* random, const Math::BlockBox& blockBox,
                         std::shared_ptr<Math::Direction> direction, MineshaftGenerator::Type type);
        MineshaftCorridor(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static Math::BlockBox method_14714(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                          std::mt19937* random, int i, int j, int k,
                                          std::shared_ptr<Math::Direction> direction);
    };

    class MineshaftCrossing : public MineshaftPart {
    public:
        MineshaftCrossing(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction,
                         MineshaftGenerator::Type type);
        MineshaftCrossing(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
        static Math::BlockBox method_14717(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                          std::mt19937* random, int i, int j, int k,
                                          std::shared_ptr<Math::Direction> direction);
    };

    class MineshaftStairs : public MineshaftPart {
    public:
        MineshaftStairs(int i, const Math::BlockBox& blockBox, std::shared_ptr<Math::Direction> direction,
                      MineshaftGenerator::Type type);
        MineshaftStairs(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        static Math::BlockBox method_14720(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                          std::mt19937* random, int i, int j, int k,
                                          std::shared_ptr<Math::Direction> direction);
    };

    class MineshaftRoom : public MineshaftPart {
    public:
        MineshaftRoom(int i, std::mt19937* random, const Math::BlockBox& blockBox,
                     std::shared_ptr<Math::Direction> direction, MineshaftGenerator::Type type);
        MineshaftRoom(StructureManager* structureManager, std::shared_ptr<CompoundTag> compoundTag);
        bool generate(IWorld* var1, std::mt19937* var2, const Math::BlockBox& var3, const ChunkPos& var4) override;
        void toNbt(std::shared_ptr<CompoundTag> var1) override;
        void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                         std::vector<std::shared_ptr<StructurePiece>>& list, std::mt19937* random) override;
    };
};

} // namespace world::structure
