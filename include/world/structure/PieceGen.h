#pragma once

#include "world/structure/StructureContext.h"

#include <cstdint>
#include <functional>
#include <string>

class Random;

namespace world::structure {

/**
 * PieceGen — C++ port of Java's StructurePieceWithDimensions write-side
 * helpers, operating directly on a StructureContext block volume.
 *
 * Mirrors net.minecraft.structure.StructurePiece:
 *  - random horizontal facing + mirror/rotation (setOrientation)
 *  - bounding box with width/depth swapped for east/west facings
 *  - applyX/applyY/applyZTransform local->world mapping
 *  - addBlock with BlockMirror + BlockRotation applied to block-state props
 *  - fill / fillWithOutline / fillDown (method_14936)
 *  - addChest (method_14916 facing pick) / addDispenser with ChestLoot records
 *  - method_14839 ground snap (MOTION_BLOCKING_NO_LEAVES average)
 *
 * Facing ids follow Java Direction horizontal ordinals used by
 * Direction.Type.HORIZONTAL.random: 0= north, 1= east, 2= south, 3= west.
 */
class PieceGen {
public:
    PieceGen(StructureContext& context,
             int startX, int startY, int startZ,
             int width, int height, int depth,
             int facing);

    // Java StructurePieceWithDimensions.method_14839: average the
    // MOTION_BLOCKING_NO_LEAVES surface over the whole footprint and shift
    // the piece's minY so local y=0 sits on it. Returns false when the
    // footprint has no sample columns (Java returns false -> skip piece).
    bool groundSnap(int i = 0);

    bool snapped() const { return snapped_; }

    // ---- Java transforms (world coords out) ----
    int applyX(int i, int j) const;
    int applyY(int i) const;
    int applyZ(int i, int j) const;

    // Java addBlock: transform, clip to the volume, mirror+rotate state
    // props, write. `state` is a Blocks::stateId() result.
    void addBlock(int x, int y, int z, std::uint16_t state);

    // Java getBlockAt: local coords -> world read; air outside the volume.
    std::uint16_t getBlockAt(int x, int y, int z) const;

    // Java fill(): clear a local-space box to air.
    void fill(int minX, int minY, int minZ, int maxX, int maxY, int maxZ);

    // Java fillWithOutline(world, box, ..., shell, inside, existingOnly)
    void fillOutline(int minX, int minY, int minZ,
                     int maxX, int maxY, int maxZ,
                     std::uint16_t shell, std::uint16_t inside,
                     bool existingOnly);

    // Java fillWithOutline(..., replaceBlocks, random, blockRandomizer):
    // blockFor(localX, localY, localZ, isShell) -> state id.
    void fillOutlineRandom(int minX, int minY, int minZ,
                           int maxX, int maxY, int maxZ,
                           bool existingOnly, Random& rng,
                           const std::function<std::uint16_t(
                               int, int, int, bool)>& blockFor);

    // Java method_14936: fill downward from (x,y,z) while air/fluid.
    void fillDown(std::uint16_t state, int x, int y, int z);

    // Java addChest: world-space facing pick (method_14916) + loot record.
    // Returns false when the target cell is outside the volume or already
    // a chest (Java semantics — caller's `placedX` flag stays false).
    bool addChest(int x, int y, int z, const std::string& lootTable);

    // Java addDispenser: facing prop state + loot record.
    bool addDispenser(int x, int y, int z, int facingDir,
                      const std::string& lootTable);

    // Bounding box in world coords (for intersects/contains tests).
    int boxMinX() const { return minX_; }
    int boxMinY() const { return minY_; }
    int boxMinZ() const { return minZ_; }
    int boxMaxX() const { return maxX_; }
    int boxMaxY() const { return maxY_; }
    int boxMaxZ() const { return maxZ_; }
    int width() const { return maxX_ - minX_ + 1; }
    int height() const { return maxY_ - minY_ + 1; }
    int depth() const { return maxZ_ - minZ_ + 1; }

private:
    std::uint16_t transformState(std::uint16_t state) const;
    void writeWorld(int wx, int wy, int wz, std::uint16_t state);
    bool worldContains(int wx, int wy, int wz) const;
    std::uint16_t worldGet(int wx, int wy, int wz) const;
    bool worldIsOpaque(int wx, int wy, int wz) const;

    StructureContext& c_;
    int minX_, minY_, minZ_, maxX_, maxY_, maxZ_;
    int facing_ = -1;      // 0=N 1=E 2=S 3=W, -1 = none
    int mirror_ = 0;       // 0=NONE 1=LEFT_RIGHT 2=FRONT_BACK
    int rotation_ = 0;     // quarter turns clockwise (0..3)
    bool snapped_ = false;
};

} // namespace world::structure
