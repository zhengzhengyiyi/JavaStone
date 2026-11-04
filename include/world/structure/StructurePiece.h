#pragma once

#include "util/math/BlockPos.h"
#include "util/math/Box.h"
#include "util/math/ChunkPos.h"
#include "util/BlockMirror.h"
#include "util/BlockRotation.h"
#include "block/BlockState.h"
// #include "nbt/CompoundTag.h"

#include <vector>
#include <memory>
#include <cstdint>

namespace world::structure {

class StructurePieceType;
class IWorld;
class BlockView;
class CollisionView;
class Random;
class Identifier;

// Placeholder for CompoundTag
class CompoundTag {
public:
    CompoundTag() = default;
};

class StructurePiece;

class BlockRandomizer {
protected:
    block::BlockState block;

public:
    BlockRandomizer() : block(block::BlockState()) {}
    virtual void setBlock(Random* var1, int var2, int var3, int var4, bool var5) = 0;
    block::BlockState getBlock() const { return block; }
};

class StructurePiece {
protected:
    static const block::BlockState AIR;
    std::shared_ptr<Math::Direction> facing = nullptr;
    util::BlockMirror mirror = util::BlockMirror::NONE;
    util::BlockRotation rotation = util::BlockRotation::NONE;
    int field_15316 = 0;
    std::shared_ptr<StructurePieceType> type;

public:
    StructurePiece(std::shared_ptr<StructurePieceType> type, int i);
    // StructurePiece(std::shared_ptr<StructurePieceType> type, std::shared_ptr<CompoundTag> tag);

    // virtual std::shared_ptr<CompoundTag> getTag();
    virtual void toNbt(std::shared_ptr<CompoundTag> var1) = 0;
    virtual void method_14918(std::shared_ptr<StructurePiece> structurePiece,
                             std::vector<std::shared_ptr<StructurePiece>>& list, Random* random);
    virtual bool generate(IWorld* var1, Random* var2, const Math::BlockBox& var3, const util::math::ChunkPos& var4) = 0;

    Math::BlockBox getBoundingBox() const { return boundingBox; }
    int method_14923() const { return field_15316; }
    bool method_16654(const util::math::ChunkPos& chunkPos, int i);

    static std::shared_ptr<StructurePiece> method_14932(const std::vector<std::shared_ptr<StructurePiece>>& list,
                                                         const Math::BlockBox& blockBox);
    bool method_14937(BlockView* blockView, const Math::BlockBox& blockBox);

    int applyXTransform(int i, int j);
    int applyYTransform(int i);
    int applyZTransform(int i, int j);

    Math::BlockBox boundingBox;

    void addBlock(IWorld* world, const block::BlockState& block, int x, int y, int z, const Math::BlockBox& blockBox);
    block::BlockState getBlockAt(BlockView* blockView, int x, int y, int z, const Math::BlockBox& blockBox);
    bool isUnderSeaLevel(CollisionView* collisionView, int x, int z, int y, const Math::BlockBox& blockBox);

    void fill(IWorld* world, const Math::BlockBox& bounds, int minX, int minY, int minZ, int maxX, int maxY, int i);
    void fillWithOutline(IWorld* world, const Math::BlockBox& blockBox, int i, int j, int k, int l, int m, int n,
                        const block::BlockState& blockState, const block::BlockState& inside, bool bl);
    void fillWithOutline(IWorld* iWorld, const Math::BlockBox& blockBox, int minX, int minY, int minZ,
                        int maxX, int maxY, int maxZ, bool replaceBlocks, Random* random, BlockRandomizer* blockRandomizer);
    void fillWithOutlineUnderSealevel(IWorld* iWorld, const Math::BlockBox& blockBox, Random* random, float f,
                                     int i, int j, int k, int l, int m, int n, const block::BlockState& blockState,
                                     const block::BlockState& blockState2, bool bl, bool bl2);
    void addBlockWithRandomThreshold(IWorld* world, const Math::BlockBox& bounds, Random* random, float threshold,
                                    int x, int y, int z, const block::BlockState& blockState);
    void method_14919(IWorld* world, const Math::BlockBox& bounds, int minX, int minY, int minZ,
                      int maxX, int maxY, int maxZ, const block::BlockState& block, bool bl);
    void method_14936(IWorld* world, const block::BlockState& blockState, int x, int y, int z, const Math::BlockBox& blockBox);

    bool addChest(IWorld* world, const Math::BlockBox& boundingBox, Random* random, int x, int y, int z,
                  const Identifier& lootTableId);
    static block::BlockState method_14916(BlockView* blockView, const Math::BlockPos& blockPos, const block::BlockState& blockState);
    bool addChest(IWorld* world, const Math::BlockBox& boundingBox, Random* random, const Math::BlockPos& pos,
                  const Identifier& lootTableId, const block::BlockState* block);
    bool addDispenser(IWorld* world, const Math::BlockBox& boundingBox, Random* random, int x, int y, int z,
                      Math::Direction facing, const Identifier& lootTbaleId);

    void translate(int x, int y, int z);
    std::shared_ptr<Math::Direction> getFacing() const { return facing; }
    void setOrientation(std::shared_ptr<Math::Direction> orientation);
    util::BlockRotation getRotation() const { return rotation; }
    std::shared_ptr<StructurePieceType> getType() const { return type; }
};

} // namespace world::structure
