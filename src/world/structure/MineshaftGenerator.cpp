#include "world/structure/MineshaftGenerator.h"

#include "block/BlockClass.h"
#include "block/Blocks.h"
#include "world/ChestLoot.h"
#include "world/ChunkSerializer.h"
#include "world/gen/ChunkRandom.h"
#include "util/Random.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace world::structure {

namespace {

// ---------------------------------------------------------------------------
// Java: Direction (horizontal only — mineshaft pieces never use vertical)
// ---------------------------------------------------------------------------
enum class Dir { North, South, West, East };

// ---------------------------------------------------------------------------
// Java: BlockBox (inclusive bounds)
// ---------------------------------------------------------------------------
struct Box {
    int minX = 0, minY = 0, minZ = 0;
    int maxX = 0, maxY = 0, maxZ = 0;

    bool intersects(const Box& o) const {
        return minX <= o.maxX && maxX >= o.minX &&
               minY <= o.maxY && maxY >= o.minY &&
               minZ <= o.maxZ && maxZ >= o.minZ;
    }
    bool contains(int x, int y, int z) const {
        return x >= minX && x <= maxX && y >= minY && y <= maxY &&
               z >= minZ && z <= maxZ;
    }
    int countX() const { return maxX - minX + 1; }
    int countY() const { return maxY - minY + 1; }
    int countZ() const { return maxZ - minZ + 1; }
};

// ---------------------------------------------------------------------------
// Java: MineshaftFeature.Type
// ---------------------------------------------------------------------------
enum class ShaftType { Normal, Mesa };

// ---------------------------------------------------------------------------
// Java: MineshaftGenerator.MineshaftPart and subclasses.
// `hasFacing` mirrors whether setOrientation() was called: corridor and
// stairs have a facing (local coords are transformed into the box), while
// room and crossing keep the identity transform and use world coords.
// ---------------------------------------------------------------------------
enum class PieceKind { Room, Corridor, Crossing, Stairs };

struct Piece {
    PieceKind kind = PieceKind::Room;
    int depth = 0;                 // Java field_15316 / method_14923()
    ShaftType type = ShaftType::Normal;
    Box box;
    bool hasFacing = false;
    Dir facing = Dir::North;
    // MineshaftCorridor
    bool hasRails = false;
    bool hasCobwebs = false;
    bool hasSpawner = false;
    int length = 0;
    // MineshaftCrossing
    bool twoFloors = false;
    // MineshaftRoom entrances (world-space boxes)
    std::vector<Box> entrances;
};

// ---------------------------------------------------------------------------
// World view over the StructureContext block volume. Reads outside the
// volume return air — the same clip Java gets from the per-chunk
// BlockBox passed to StructurePiece.generate().
// ---------------------------------------------------------------------------
struct View {
    StructureContext& c;
    std::uint16_t air = 0;

    bool inside(int wx, int wy, int wz) const {
        return wx >= c.originX && wx < c.originX + c.width &&
               wz >= c.originZ && wz < c.originZ + c.depth &&
               wy >= c.minY && wy < c.minY + c.height;
    }
    std::uint16_t get(int wx, int wy, int wz) const {
        if (!inside(wx, wy, wz)) return air;
        const int lx = wx - c.originX;
        const int lz = wz - c.originZ;
        return c.blocks[(static_cast<std::size_t>(wy - c.minY) * c.depth + lz) *
                        c.width + lx];
    }
    void set(int wx, int wy, int wz, std::uint16_t id) {
        if (!inside(wx, wy, wz)) return;
        const int lx = wx - c.originX;
        const int lz = wz - c.originZ;
        c.blocks[(static_cast<std::size_t>(wy - c.minY) * c.depth + lz) *
                 c.width + lx] = id;
    }
    bool isAir(std::uint16_t id) const { return id == air; }
    bool isFluid(std::uint16_t id) const {
        return block::Blocks::fromRawId(id).fluid;
    }
    // Java: CollisionView.getTop(OCEAN_FLOOR_WG) — topmost solid (seabed).
    int oceanFloorTop(int wx, int wz) const {
        return world::ChunkSerializer::surfaceYAfterCavesSolid(c.worldSeed, wx, wz);
    }
};

// ---------------------------------------------------------------------------
// StructurePiece coordinate transforms (identity when the piece has no
// facing — room and crossing store world coords directly).
// ---------------------------------------------------------------------------
int applyX(const Piece& p, int i, int j) {
    if (!p.hasFacing) return i;
    switch (p.facing) {
        case Dir::North:
        case Dir::South: return p.box.minX + i;
        case Dir::West: return p.box.maxX - j;
        case Dir::East: return p.box.minX + j;
    }
    return i;
}

int applyY(const Piece& p, int i) {
    if (!p.hasFacing) return i;
    return i + p.box.minY;
}

int applyZ(const Piece& p, int i, int j) {
    if (!p.hasFacing) return j;
    switch (p.facing) {
        case Dir::North: return p.box.maxZ - j;
        case Dir::South: return p.box.minZ + j;
        case Dir::West:
        case Dir::East: return p.box.minZ + i;
    }
    return j;
}

// Java: StructurePiece.method_14932 — first piece whose box intersects.
bool intersectsAny(const std::vector<Piece>& pieces, const Box& box) {
    for (const Piece& p : pieces) {
        if (p.box.intersects(box)) return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// StructurePiece write/read helpers, clipped to the snapshot volume.
// ---------------------------------------------------------------------------
void addBlock(View& v, const Box& clip, const Piece& p,
              std::uint16_t id, int x, int y, int z) {
    const int wx = applyX(p, x, z);
    const int wy = applyY(p, y);
    const int wz = applyZ(p, x, z);
    if (!clip.contains(wx, wy, wz)) return;
    v.set(wx, wy, wz, id);
}

std::uint16_t getBlockAt(View& v, const Box& clip, const Piece& p,
                         int x, int y, int z) {
    const int wx = applyX(p, x, z);
    const int wy = applyY(p, y);
    const int wz = applyZ(p, x, z);
    if (!clip.contains(wx, wy, wz)) return v.air;
    return v.get(wx, wy, wz);
}

// Java: isUnderSeaLevel(view, a, b, c, box) — the decompiled arg order maps
// to applyXTransform(a, c), applyYTransform(b + 1), applyZTransform(a, c)
// and compares against the ocean-floor heightmap.
bool isUnderSeaLevel(View& v, const Box& clip, const Piece& p,
                     int a, int b, int c) {
    const int wx = applyX(p, a, c);
    const int wy = applyY(p, b + 1);
    const int wz = applyZ(p, a, c);
    if (!clip.contains(wx, wy, wz)) return false;
    return wy < v.oceanFloorTop(wx, wz);
}

// Java: method_14937 — true when any face cell of the piece box expanded by
// one contains a liquid block (piece is skipped entirely).
bool touchesLiquid(View& v, const Box& clip, const Piece& p) {
    const Box& b = p.box;
    const int i = std::max(b.minX - 1, clip.minX);
    const int j = std::max(b.minY - 1, clip.minY);
    const int k = std::max(b.minZ - 1, clip.minZ);
    const int l = std::min(b.maxX + 1, clip.maxX);
    const int m = std::min(b.maxY + 1, clip.maxY);
    const int n = std::min(b.maxZ + 1, clip.maxZ);
    for (int x = i; x <= l; ++x)
        for (int z = k; z <= n; ++z) {
            if (v.isFluid(v.get(x, j, z)) || v.isFluid(v.get(x, m, z)))
                return true;
        }
    for (int x = i; x <= l; ++x)
        for (int y = j; y <= m; ++y) {
            if (v.isFluid(v.get(x, y, k)) || v.isFluid(v.get(x, y, n)))
                return true;
        }
    for (int z = k; z <= n; ++z)
        for (int y = j; y <= m; ++y) {
            if (v.isFluid(v.get(i, y, z)) || v.isFluid(v.get(l, y, z)))
                return true;
        }
    return false;
}

// Java: fillWithOutline(world, box, minX..maxZ, shell, inside, existingOnly)
void fillOutline(View& v, const Box& clip, const Piece& p,
                 int minX, int minY, int minZ,
                 int maxX, int maxY, int maxZ,
                 std::uint16_t shell, std::uint16_t inside,
                 bool existingOnly) {
    for (int y = minY; y <= maxY; ++y)
        for (int x = minX; x <= maxX; ++x)
            for (int z = minZ; z <= maxZ; ++z) {
                if (existingOnly && v.isAir(getBlockAt(v, clip, p, x, y, z)))
                    continue;
                const bool edge = (y == minY || y == maxY || x == minX ||
                                   x == maxX || z == minZ || z == maxZ);
                addBlock(v, clip, p, edge ? shell : inside, x, y, z);
            }
}

// Java: fillWithOutlineUnderSealevel — per-cell nextFloat() first, exactly
// like the Java short-circuit order.
void fillUnderSealevel(View& v, const Box& clip, const Piece& p,
                       Random& rng, float chance,
                       int minX, int minY, int minZ,
                       int maxX, int maxY, int maxZ,
                       std::uint16_t shell, std::uint16_t inside,
                       bool existingOnly, bool requireUnder) {
    for (int y = minY; y <= maxY; ++y)
        for (int x = minX; x <= maxX; ++x)
            for (int z = minZ; z <= maxZ; ++z) {
                if (rng.nextFloat() > chance) continue;
                if (existingOnly && v.isAir(getBlockAt(v, clip, p, x, y, z)))
                    continue;
                if (requireUnder && !isUnderSeaLevel(v, clip, p, x, y, z))
                    continue;
                const bool edge = (y == minY || y == maxY || x == minX ||
                                   x == maxX || z == minZ || z == maxZ);
                addBlock(v, clip, p, edge ? shell : inside, x, y, z);
            }
}

void addBlockWithRandomThreshold(View& v, const Box& clip, const Piece& p,
                                 Random& rng, float threshold,
                                 int x, int y, int z, std::uint16_t id) {
    if (rng.nextFloat() < threshold)
        addBlock(v, clip, p, id, x, y, z);
}

// Java: method_14919 — ellipsoid fill (room dome carve).
void fillEllipsoid(View& v, const Box& clip, const Piece& p,
                   int minX, int minY, int minZ,
                   int maxX, int maxY, int maxZ,
                   std::uint16_t id, bool skipExistingAir) {
    const float fx = static_cast<float>(maxX - minX + 1);
    const float fy = static_cast<float>(maxY - minY + 1);
    const float fz = static_cast<float>(maxZ - minZ + 1);
    const float cx = static_cast<float>(minX) + fx / 2.0f;
    const float cz = static_cast<float>(minZ) + fz / 2.0f;
    for (int y = minY; y <= maxY; ++y) {
        const float ly = static_cast<float>(y - minY) / fy;
        for (int x = minX; x <= maxX; ++x) {
            const float nx = (static_cast<float>(x) - cx) / (fx * 0.5f);
            for (int z = minZ; z <= maxZ; ++z) {
                const float nz = (static_cast<float>(z) - cz) / (fz * 0.5f);
                const float q = nx * nx + ly * ly + nz * nz;
                if (skipExistingAir &&
                    v.isAir(getBlockAt(v, clip, p, x, y, z)))
                    continue;
                if (q > 1.05f) continue;
                addBlock(v, clip, p, id, x, y, z);
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Block ids used by the pieces (resolved once per generate() call).
// ---------------------------------------------------------------------------
struct ShaftBlocks {
    std::uint16_t air = 0;
    std::uint16_t planks = 0;
    std::uint16_t fenceWest = 0;
    std::uint16_t fenceEast = 0;
    std::uint16_t railNorthSouth = 0;
    std::uint16_t railEastWest = 0;
    std::uint16_t railRandomA = 0;
    std::uint16_t railRandomB = 0;
    std::uint16_t torchNorth = 0;
    std::uint16_t torchSouth = 0;
    std::uint16_t cobweb = 0;
    std::uint16_t dirt = 0;
    std::uint16_t spawner = 0;
    std::uint16_t chest = 0;
};

ShaftBlocks resolveBlocks(ShaftType type) {
    ShaftBlocks b;
    b.air = static_cast<std::uint16_t>(block::BlockId::AIR);
    const std::string wood =
        type == ShaftType::Mesa ? "minecraft:dark_oak" : "minecraft:oak";
    const std::string fenceName = wood + "_fence";
    const std::unordered_map<std::string, std::string> noConn = {
        {"up", "false"}, {"north", "false"},
        {"east", "false"}, {"south", "false"}, {"west", "false"}};
    auto withWest = noConn;
    withWest["west"] = "true";
    auto withEast = noConn;
    withEast["east"] = "true";
    b.planks = static_cast<std::uint16_t>(
        block::Blocks::stateId(wood + "_planks", {}));
    b.fenceWest = static_cast<std::uint16_t>(
        block::Blocks::stateId(fenceName, withWest));
    b.fenceEast = static_cast<std::uint16_t>(
        block::Blocks::stateId(fenceName, withEast));
    b.railNorthSouth = static_cast<std::uint16_t>(block::Blocks::stateId(
        "minecraft:rail", {{"shape", "north_south"}}));
    b.railEastWest = static_cast<std::uint16_t>(block::Blocks::stateId(
        "minecraft:rail", {{"shape", "east_west"}}));
    b.torchNorth = static_cast<std::uint16_t>(block::Blocks::stateId(
        "minecraft:wall_torch", {{"facing", "north"}}));
    b.torchSouth = static_cast<std::uint16_t>(block::Blocks::stateId(
        "minecraft:wall_torch", {{"facing", "south"}}));
    b.cobweb = static_cast<std::uint16_t>(
        block::Blocks::getId("minecraft:cobweb"));
    b.dirt = static_cast<std::uint16_t>(
        block::Blocks::getId("minecraft:dirt"));
    b.spawner = static_cast<std::uint16_t>(block::Blocks::stateId(
        "minecraft:spawner", {{"mob", "silverfish"}}));
    b.chest = static_cast<std::uint16_t>(
        block::Blocks::getId("minecraft:chest"));
    // Java addChest picks a random flat rail shape per chest.
    b.railRandomA = b.railNorthSouth;
    b.railRandomB = b.railEastWest;
    return b;
}

// ---------------------------------------------------------------------------
// Java: MineshaftCorridor.generate + helpers
// ---------------------------------------------------------------------------

// Java: method_14719 — requires solid block above the whole width.
bool supportHasCeiling(View& v, const Box& clip, const Piece& p,
                       int i, int j, int k, int l) {
    for (int m = i; m <= j; ++m) {
        if (v.isAir(getBlockAt(v, clip, p, m, k + 1, l))) return false;
    }
    return true;
}

// Java: method_14713 — fence posts + plank cap / wall torches every 5.
void corridorSupports(View& v, const Box& clip, Piece& p, Random& rng,
                      const ShaftBlocks& b,
                      int i, int j, int k, int l, int m) {
    if (!supportHasCeiling(v, clip, p, i, m, l, k)) return;
    fillOutline(v, clip, p, i, j, k, i, l - 1, k, b.fenceWest, b.air, false);
    fillOutline(v, clip, p, m, j, k, m, l - 1, k, b.fenceEast, b.air, false);
    if (rng.nextInt(4) == 0) {
        addBlock(v, clip, p, b.planks, i, l, k);
        addBlock(v, clip, p, b.planks, m, l, k);
    } else {
        fillOutline(v, clip, p, i, l, k, m, l, k, b.planks, b.air, false);
        addBlockWithRandomThreshold(v, clip, p, rng, 0.05f,
                                    i + 1, l, k - 1, b.torchNorth);
        addBlockWithRandomThreshold(v, clip, p, rng, 0.05f,
                                    i + 1, l, k + 1, b.torchSouth);
    }
}

// Java: method_14715 — cobweb with probability when buried.
void cobwebChance(View& v, const Box& clip, Piece& p, Random& rng,
                  const ShaftBlocks& b, float chance,
                  int i, int j, int k) {
    if (isUnderSeaLevel(v, clip, p, i, j, k))
        addBlockWithRandomThreshold(v, clip, p, rng, chance, i, j, k,
                                    b.cobweb);
}

// Java: addChest — rail block + chest minecart entity. We place the rail
// and a chest block above it (no entity/loot in the structure pass).
void addChest(View& v, const Box& clip, Piece& p, Random& rng,
              const ShaftBlocks& b, int x, int y, int z) {
    const int wx = applyX(p, x, z);
    const int wy = applyY(p, y);
    const int wz = applyZ(p, x, z);
    if (!clip.contains(wx, wy, wz)) return;
    if (!v.isAir(v.get(wx, wy, wz))) return;
    if (v.isAir(v.get(wx, wy - 1, wz))) return;
    v.set(wx, wy, wz, rng.nextBoolean() ? b.railRandomA : b.railRandomB);
    v.set(wx, wy + 1, wz, b.chest);
    ChestLoot::record(v.c.dimension, wx, wy + 1, wz,
                      "chests/abandoned_mineshaft", v.c.worldSeed);
}

void generateCorridor(View& v, const Box& clip, Piece& p, Random& rng,
                      const ShaftBlocks& b) {
    if (touchesLiquid(v, clip, p)) return;
    const int m = p.length * 5 - 1;
    fillOutline(v, clip, p, 0, 0, 0, 2, 1, m, b.air, b.air, false);
    fillUnderSealevel(v, clip, p, rng, 0.8f, 0, 2, 0, 2, 2, m,
                      b.air, b.air, false, false);
    if (p.hasCobwebs) {
        fillUnderSealevel(v, clip, p, rng, 0.6f, 0, 0, 0, 2, 1, m,
                          b.cobweb, b.air, false, true);
    }
    for (int n = 0; n < p.length; ++n) {
        const int o = 2 + n * 5;
        corridorSupports(v, clip, p, rng, b, 0, 0, o, 2, 2);
        cobwebChance(v, clip, p, rng, b, 0.1f, 0, 2, o - 1);
        cobwebChance(v, clip, p, rng, b, 0.1f, 2, 2, o - 1);
        cobwebChance(v, clip, p, rng, b, 0.1f, 0, 2, o + 1);
        cobwebChance(v, clip, p, rng, b, 0.1f, 2, 2, o + 1);
        cobwebChance(v, clip, p, rng, b, 0.05f, 0, 2, o - 2);
        cobwebChance(v, clip, p, rng, b, 0.05f, 2, 2, o - 2);
        cobwebChance(v, clip, p, rng, b, 0.05f, 0, 2, o + 2);
        cobwebChance(v, clip, p, rng, b, 0.05f, 2, 2, o + 2);
        if (rng.nextInt(100) == 0)
            addChest(v, clip, p, rng, b, 2, 0, o - 1);
        if (rng.nextInt(100) == 0)
            addChest(v, clip, p, rng, b, 0, 0, o + 1);
        if (!p.hasCobwebs || p.hasSpawner) continue;
        const int q = o - 1 + rng.nextInt(3);
        const int wx = applyX(p, 1, q);
        const int wy = applyY(p, 0);
        const int wz = applyZ(p, 1, q);
        if (clip.contains(wx, wy, wz) &&
            isUnderSeaLevel(v, clip, p, 1, 0, q)) {
            p.hasSpawner = true;
            v.set(wx, wy, wz, b.spawner);
        }
    }
    for (int n = 0; n <= 2; ++n) {
        for (int o = 0; o <= m; ++o) {
            if (!v.isAir(getBlockAt(v, clip, p, n, -1, o)) ||
                !isUnderSeaLevel(v, clip, p, n, -1, o))
                continue;
            addBlock(v, clip, p, b.planks, n, -1, o);
        }
    }
    if (p.hasRails) {
        for (int o = 0; o <= m; ++o) {
            const std::uint16_t below =
                getBlockAt(v, clip, p, 1, -1, o);
            if (v.isAir(below) || !block::Blocks::fromRawId(below).solid)
                continue;
            const float f = isUnderSeaLevel(v, clip, p, 1, 0, o) ? 0.7f : 0.9f;
            addBlockWithRandomThreshold(v, clip, p, rng, f, 1, 0, o,
                                        b.railNorthSouth);
        }
    }
}

// ---------------------------------------------------------------------------
// Java: MineshaftCrossing.generate + method_14716 pillar helper
// ---------------------------------------------------------------------------
void crossingPillar(View& v, const Box& clip, Piece& p,
                    const ShaftBlocks& b,
                    int x, int y0, int z, int y1) {
    if (!v.isAir(getBlockAt(v, clip, p, x, y1 + 1, z))) {
        fillOutline(v, clip, p, x, y0, z, x, y1, z, b.planks, b.air, false);
    }
}

void generateCrossing(View& v, const Box& clip, Piece& p, Random& rng,
                      const ShaftBlocks& b) {
    (void)rng;
    if (touchesLiquid(v, clip, p)) return;
    const Box& bb = p.box;
    if (p.twoFloors) {
        fillOutline(v, clip, p, bb.minX + 1, bb.minY, bb.minZ,
                    bb.maxX - 1, bb.minY + 3 - 1, bb.maxZ,
                    b.air, b.air, false);
        fillOutline(v, clip, p, bb.minX, bb.minY, bb.minZ + 1,
                    bb.maxX, bb.minY + 3 - 1, bb.maxZ - 1,
                    b.air, b.air, false);
        fillOutline(v, clip, p, bb.minX + 1, bb.maxY - 2, bb.minZ,
                    bb.maxX - 1, bb.maxY, bb.maxZ,
                    b.air, b.air, false);
        fillOutline(v, clip, p, bb.minX, bb.maxY - 2, bb.minZ + 1,
                    bb.maxX, bb.maxY, bb.maxZ - 1,
                    b.air, b.air, false);
        fillOutline(v, clip, p, bb.minX + 1, bb.minY + 3, bb.minZ + 1,
                    bb.maxX - 1, bb.minY + 3, bb.maxZ - 1,
                    b.air, b.air, false);
    } else {
        fillOutline(v, clip, p, bb.minX + 1, bb.minY, bb.minZ,
                    bb.maxX - 1, bb.maxY, bb.maxZ,
                    b.air, b.air, false);
        fillOutline(v, clip, p, bb.minX, bb.minY, bb.minZ + 1,
                    bb.maxX, bb.maxY, bb.maxZ - 1,
                    b.air, b.air, false);
    }
    crossingPillar(v, clip, p, b, bb.minX + 1, bb.minY, bb.minZ + 1, bb.maxY);
    crossingPillar(v, clip, p, b, bb.minX + 1, bb.minY, bb.maxZ - 1, bb.maxY);
    crossingPillar(v, clip, p, b, bb.maxX - 1, bb.minY, bb.minZ + 1, bb.maxY);
    crossingPillar(v, clip, p, b, bb.maxX - 1, bb.minY, bb.maxZ - 1, bb.maxY);
    for (int x = bb.minX; x <= bb.maxX; ++x) {
        for (int z = bb.minZ; z <= bb.maxZ; ++z) {
            if (!v.isAir(getBlockAt(v, clip, p, x, bb.minY - 1, z)) ||
                !isUnderSeaLevel(v, clip, p, x, bb.minY - 1, z))
                continue;
            addBlock(v, clip, p, b.planks, x, bb.minY - 1, z);
        }
    }
}

// ---------------------------------------------------------------------------
// Java: MineshaftStairs.generate
// ---------------------------------------------------------------------------
void generateStairs(View& v, const Box& clip, Piece& p, Random& rng,
                    const ShaftBlocks& b) {
    (void)rng;
    if (touchesLiquid(v, clip, p)) return;
    fillOutline(v, clip, p, 0, 5, 0, 2, 7, 1, b.air, b.air, false);
    fillOutline(v, clip, p, 0, 0, 7, 2, 2, 8, b.air, b.air, false);
    for (int i = 0; i < 5; ++i) {
        fillOutline(v, clip, p, 0, 5 - i - (i < 4 ? 1 : 0), 2 + i,
                    2, 7 - i, 2 + i, b.air, b.air, false);
    }
}

// ---------------------------------------------------------------------------
// Java: MineshaftRoom.generate
// ---------------------------------------------------------------------------
void generateRoom(View& v, const Box& clip, Piece& p, Random& rng,
                  const ShaftBlocks& b) {
    (void)rng;
    if (touchesLiquid(v, clip, p)) return;
    const Box& bb = p.box;
    fillOutline(v, clip, p, bb.minX, bb.minY, bb.minZ,
                bb.maxX, bb.minY, bb.maxZ, b.dirt, b.air, true);
    fillOutline(v, clip, p, bb.minX, bb.minY + 1, bb.minZ,
                bb.maxX, std::min(bb.minY + 3, bb.maxY), bb.maxZ,
                b.air, b.air, false);
    for (const Box& e : p.entrances) {
        fillOutline(v, clip, p, e.minX, e.maxY - 2, e.minZ,
                    e.maxX, e.maxY, e.maxZ, b.air, b.air, false);
    }
    fillEllipsoid(v, clip, p, bb.minX, bb.minY + 4, bb.minZ,
                  bb.maxX, bb.maxY, bb.maxZ, b.air, false);
}

// ---------------------------------------------------------------------------
// Piece generation: bounding-box makers (method_14714/14717/14720)
// ---------------------------------------------------------------------------

// Java: MineshaftCrossing.method_14717
bool crossingBox(const std::vector<Piece>& pieces, Random& rng,
                 int i, int j, int k, Dir facing, Box& out) {
    Box b{i, j, k, i, j + 3 - 1, k};
    if (rng.nextInt(4) == 0) b.maxY += 4;
    switch (facing) {
        case Dir::North:
        default:
            b.minX = i - 1; b.maxX = i + 3; b.minZ = k - 4; break;
        case Dir::South:
            b.minX = i - 1; b.maxX = i + 3; b.maxZ = k + 3 + 1; break;
        case Dir::West:
            b.minX = i - 4; b.minZ = k - 1; b.maxZ = k + 3; break;
        case Dir::East:
            b.maxX = i + 3 + 1; b.minZ = k - 1; b.maxZ = k + 3; break;
    }
    if (intersectsAny(pieces, b)) return false;
    out = b;
    return true;
}

// Java: MineshaftStairs.method_14720
bool stairsBox(const std::vector<Piece>& pieces, Random& rng,
               int i, int j, int k, Dir facing, Box& out) {
    (void)rng;
    Box b{i, j - 5, k, i, j + 3 - 1, k};
    switch (facing) {
        case Dir::North:
        default:
            b.maxX = i + 3 - 1; b.minZ = k - 8; break;
        case Dir::South:
            b.maxX = i + 3 - 1; b.maxZ = k + 8; break;
        case Dir::West:
            b.minX = i - 8; b.maxZ = k + 3 - 1; break;
        case Dir::East:
            b.maxX = i + 8; b.maxZ = k + 3 - 1; break;
    }
    if (intersectsAny(pieces, b)) return false;
    out = b;
    return true;
}

// Java: MineshaftCorridor.method_14714 — box shrinks until it fits.
bool corridorBox(const std::vector<Piece>& pieces, Random& rng,
                 int i, int j, int k, Dir facing, Box& out) {
    Box b{i, j, k, i, j + 3 - 1, k};
    int l;
    for (l = rng.nextInt(3) + 2; l > 0; --l) {
        const int m = l * 5;
        switch (facing) {
            case Dir::North:
            default:
                b.maxX = i + 3 - 1; b.minZ = k - (m - 1); break;
            case Dir::South:
                b.maxX = i + 3 - 1; b.maxZ = k + m - 1; break;
            case Dir::West:
                b.minX = i - (m - 1); b.maxZ = k + 3 - 1; break;
            case Dir::East:
                b.maxX = i + m - 1; b.maxZ = k + 3 - 1; break;
        }
        if (!intersectsAny(pieces, b)) break;
    }
    if (l <= 0) return false;
    out = b;
    return true;
}

// Java: MineshaftGenerator.method_14712 — pick a child piece kind.
bool makePiece(std::vector<Piece>& pieces, Random& rng,
               int i, int j, int k, Dir facing, int depth,
               ShaftType type, Piece& out) {
    const int m = rng.nextInt(100);
    if (m >= 80) {
        Box b;
        if (crossingBox(pieces, rng, i, j, k, facing, b)) {
            out.kind = PieceKind::Crossing;
            out.depth = depth;
            out.type = type;
            out.box = b;
            out.facing = facing;
            out.twoFloors = b.countY() > 3;
            return true;
        }
    } else if (m >= 70) {
        Box b;
        if (stairsBox(pieces, rng, i, j, k, facing, b)) {
            out.kind = PieceKind::Stairs;
            out.depth = depth;
            out.type = type;
            out.box = b;
            out.hasFacing = true;
            out.facing = facing;
            return true;
        }
    } else {
        Box b;
        if (corridorBox(pieces, rng, i, j, k, facing, b)) {
            out.kind = PieceKind::Corridor;
            out.depth = depth;
            out.type = type;
            out.box = b;
            out.hasFacing = true;
            out.facing = facing;
            // MineshaftCorridor constructor: hasRails / hasCobwebs / length
            out.hasRails = rng.nextInt(3) == 0;
            out.hasCobwebs = !out.hasRails && rng.nextInt(23) == 0;
            out.length = (facing == Dir::North || facing == Dir::South)
                             ? b.countZ() / 5
                             : b.countX() / 5;
            return true;
        }
    }
    return false;
}

// ---------------------------------------------------------------------------
// Recursive children (method_14918 per piece + method_14711 tryAddPiece).
// All access goes through indices — the pieces vector reallocates on add.
// ---------------------------------------------------------------------------
constexpr std::size_t kNoPiece = static_cast<std::size_t>(-1);

void addChildren(std::vector<Piece>& pieces, Random& rng, std::size_t idx);

// Java: method_14711 — returns index of the new piece or kNoPiece.
std::size_t tryAddPiece(std::vector<Piece>& pieces, Random& rng,
                        std::size_t parentIdx,
                        int i, int j, int k, Dir facing, int depth) {
    if (depth > 8) return kNoPiece;
    const Piece& parent = pieces[parentIdx];
    if (std::abs(i - parent.box.minX) > 80 ||
        std::abs(k - parent.box.minZ) > 80)
        return kNoPiece;
    Piece child;
    if (!makePiece(pieces, rng, i, j, k, facing, depth + 1,
                   parent.type, child))
        return kNoPiece;
    pieces.push_back(child);
    const std::size_t childIdx = pieces.size() - 1;
    addChildren(pieces, rng, childIdx);
    return childIdx;
}

// Java: MineshaftStairs.method_14918
void stairsChildren(std::vector<Piece>& pieces, Random& rng,
                    std::size_t idx) {
    const Piece p = pieces[idx]; // copy — vector may realloc below
    const int i = p.depth;
    switch (p.facing) {
        case Dir::North:
        default:
            tryAddPiece(pieces, rng, idx, p.box.minX, p.box.minY,
                        p.box.minZ - 1, Dir::North, i);
            break;
        case Dir::South:
            tryAddPiece(pieces, rng, idx, p.box.minX, p.box.minY,
                        p.box.maxZ + 1, Dir::South, i);
            break;
        case Dir::West:
            tryAddPiece(pieces, rng, idx, p.box.minX - 1, p.box.minY,
                        p.box.minZ, Dir::West, i);
            break;
        case Dir::East:
            tryAddPiece(pieces, rng, idx, p.box.maxX + 1, p.box.minY,
                        p.box.minZ, Dir::East, i);
            break;
    }
}

// Java: MineshaftCrossing.method_14918
void crossingChildren(std::vector<Piece>& pieces, Random& rng,
                      std::size_t idx) {
    const Piece p = pieces[idx];
    const int i = p.depth;
    const Box bb = p.box;
    switch (p.facing) {
        case Dir::North:
        default:
            tryAddPiece(pieces, rng, idx, bb.minX + 1, bb.minY, bb.minZ - 1, Dir::North, i);
            tryAddPiece(pieces, rng, idx, bb.minX - 1, bb.minY, bb.minZ + 1, Dir::West, i);
            tryAddPiece(pieces, rng, idx, bb.maxX + 1, bb.minY, bb.minZ + 1, Dir::East, i);
            break;
        case Dir::South:
            tryAddPiece(pieces, rng, idx, bb.minX + 1, bb.minY, bb.maxZ + 1, Dir::South, i);
            tryAddPiece(pieces, rng, idx, bb.minX - 1, bb.minY, bb.minZ + 1, Dir::West, i);
            tryAddPiece(pieces, rng, idx, bb.maxX + 1, bb.minY, bb.minZ + 1, Dir::East, i);
            break;
        case Dir::West:
            tryAddPiece(pieces, rng, idx, bb.minX + 1, bb.minY, bb.minZ - 1, Dir::North, i);
            tryAddPiece(pieces, rng, idx, bb.minX + 1, bb.minY, bb.maxZ + 1, Dir::South, i);
            tryAddPiece(pieces, rng, idx, bb.minX - 1, bb.minY, bb.minZ + 1, Dir::West, i);
            break;
        case Dir::East:
            tryAddPiece(pieces, rng, idx, bb.minX + 1, bb.minY, bb.minZ - 1, Dir::North, i);
            tryAddPiece(pieces, rng, idx, bb.minX + 1, bb.minY, bb.maxZ + 1, Dir::South, i);
            tryAddPiece(pieces, rng, idx, bb.maxX + 1, bb.minY, bb.minZ + 1, Dir::East, i);
            break;
    }
    if (p.twoFloors) {
        if (rng.nextBoolean())
            tryAddPiece(pieces, rng, idx, bb.minX + 1, bb.minY + 3 + 1,
                        bb.minZ - 1, Dir::North, i);
        if (rng.nextBoolean())
            tryAddPiece(pieces, rng, idx, bb.minX - 1, bb.minY + 3 + 1,
                        bb.minZ + 1, Dir::West, i);
        if (rng.nextBoolean())
            tryAddPiece(pieces, rng, idx, bb.maxX + 1, bb.minY + 3 + 1,
                        bb.minZ + 1, Dir::East, i);
        if (rng.nextBoolean())
            tryAddPiece(pieces, rng, idx, bb.minX + 1, bb.minY + 3 + 1,
                        bb.maxZ + 1, Dir::South, i);
    }
}

// Java: MineshaftCorridor.method_14918
void corridorChildren(std::vector<Piece>& pieces, Random& rng,
                      std::size_t idx) {
    const Piece p = pieces[idx];
    const int i = p.depth;
    const int j = rng.nextInt(4);
    const Dir d = p.facing;
    const Box bb = p.box;
    auto sideY = [&]() { return bb.minY - 1 + rng.nextInt(3); };
    switch (d) {
        case Dir::North:
        default:
            if (j <= 1)
                tryAddPiece(pieces, rng, idx, bb.minX, sideY(), bb.minZ - 1, Dir::North, i);
            else if (j == 2)
                tryAddPiece(pieces, rng, idx, bb.minX - 1, sideY(), bb.minZ, Dir::West, i);
            else
                tryAddPiece(pieces, rng, idx, bb.maxX + 1, sideY(), bb.minZ, Dir::East, i);
            break;
        case Dir::South:
            if (j <= 1)
                tryAddPiece(pieces, rng, idx, bb.minX, sideY(), bb.maxZ + 1, Dir::South, i);
            else if (j == 2)
                tryAddPiece(pieces, rng, idx, bb.minX - 1, sideY(), bb.maxZ - 3, Dir::West, i);
            else
                tryAddPiece(pieces, rng, idx, bb.maxX + 1, sideY(), bb.maxZ - 3, Dir::East, i);
            break;
        case Dir::West:
            if (j <= 1)
                tryAddPiece(pieces, rng, idx, bb.minX - 1, sideY(), bb.minZ, Dir::West, i);
            else if (j == 2)
                tryAddPiece(pieces, rng, idx, bb.minX, sideY(), bb.minZ - 1, Dir::North, i);
            else
                tryAddPiece(pieces, rng, idx, bb.minX, sideY(), bb.maxZ + 1, Dir::South, i);
            break;
        case Dir::East:
            if (j <= 1)
                tryAddPiece(pieces, rng, idx, bb.maxX + 1, sideY(), bb.minZ, Dir::East, i);
            else if (j == 2)
                tryAddPiece(pieces, rng, idx, bb.maxX - 3, sideY(), bb.minZ - 1, Dir::North, i);
            else
                tryAddPiece(pieces, rng, idx, bb.maxX - 3, sideY(), bb.maxZ + 1, Dir::South, i);
            break;
    }
    // Side passages every 5 blocks, only while depth < 8 (Java: i >= 8
    // breaks out of method_14918 entirely).
    if (i >= 8) return;
    if (d == Dir::North || d == Dir::South) {
        for (int k = bb.minZ + 3; k + 3 <= bb.maxZ; k += 5) {
            const int l = rng.nextInt(5);
            if (l == 0)
                tryAddPiece(pieces, rng, idx, bb.minX - 1, bb.minY, k, Dir::West, i + 1);
            else if (l == 1)
                tryAddPiece(pieces, rng, idx, bb.maxX + 1, bb.minY, k, Dir::East, i + 1);
        }
    } else {
        for (int k = bb.minX + 3; k + 3 <= bb.maxX; k += 5) {
            const int l = rng.nextInt(5);
            if (l == 0)
                tryAddPiece(pieces, rng, idx, k, bb.minY, bb.minZ - 1, Dir::North, i + 1);
            else if (l == 1)
                tryAddPiece(pieces, rng, idx, k, bb.minY, bb.maxZ + 1, Dir::South, i + 1);
        }
    }
}

// Java: MineshaftRoom.method_14918 — four face loops with entrances.
void roomChildren(std::vector<Piece>& pieces, Random& rng,
                  std::size_t idx) {
    const Piece p = pieces[idx];
    const int i = p.depth;
    const Box bb = p.box;
    int j = bb.countY() - 3 - 1;
    if (j <= 0) j = 1;
    const int cx = bb.countX();
    const int cz = bb.countZ();

    auto trySide = [&](int k, int wx, int wy, int wz, Dir dir) {
        const std::size_t ci =
            tryAddPiece(pieces, rng, idx, wx, wy, wz, dir, i);
        if (ci == kNoPiece) return;
        const Box& cb = pieces[ci].box;
        Box e;
        // Entrance spans the child face against the room wall.
        switch (dir) {
            case Dir::North:
                e = {cb.minX, cb.minY, bb.minZ, cb.maxX, cb.maxY, bb.minZ + 1};
                break;
            case Dir::South:
                e = {cb.minX, cb.minY, bb.maxZ - 1, cb.maxX, cb.maxY, bb.maxZ};
                break;
            case Dir::West:
                e = {bb.minX, cb.minY, cb.minZ, bb.minX + 1, cb.maxY, cb.maxZ};
                break;
            case Dir::East:
                e = {bb.maxX - 1, cb.minY, cb.minZ, bb.maxX, cb.maxY, cb.maxZ};
                break;
        }
        pieces[idx].entrances.push_back(e);
    };

    // North face (z = minZ - 1), iterate x.
    for (int k = 0; k < cx;) {
        k += rng.nextInt(cx);
        if (k + 3 > cx) break;
        trySide(k, bb.minX + k, bb.minY + rng.nextInt(j) + 1,
                bb.minZ - 1, Dir::North);
        k += 4;
    }
    // South face (z = maxZ + 1), iterate x.
    for (int k = 0; k < cx;) {
        k += rng.nextInt(cx);
        if (k + 3 > cx) break;
        trySide(k, bb.minX + k, bb.minY + rng.nextInt(j) + 1,
                bb.maxZ + 1, Dir::South);
        k += 4;
    }
    // West face (x = minX - 1), iterate z.
    for (int k = 0; k < cz;) {
        k += rng.nextInt(cz);
        if (k + 3 > cz) break;
        trySide(k, bb.minX - 1, bb.minY + rng.nextInt(j) + 1,
                bb.minZ + k, Dir::West);
        k += 4;
    }
    // East face (x = maxX + 1), iterate z.
    for (int k = 0; k < cz;) {
        k += rng.nextInt(cz);
        if (k + 3 > cz) break;
        trySide(k, bb.maxX + 1, bb.minY + rng.nextInt(j) + 1,
                bb.minZ + k, Dir::East);
        k += 4;
    }
}

// Java: StructurePiece.method_14918 dispatch.
void addChildren(std::vector<Piece>& pieces, Random& rng, std::size_t idx) {
    switch (pieces[idx].kind) {
        case PieceKind::Room: roomChildren(pieces, rng, idx); break;
        case PieceKind::Corridor: corridorChildren(pieces, rng, idx); break;
        case PieceKind::Crossing: crossingChildren(pieces, rng, idx); break;
        case PieceKind::Stairs: stairsChildren(pieces, rng, idx); break;
    }
}

// ---------------------------------------------------------------------------
// Driver — MineshaftFeature.shouldStartAt + Start.initialize.
// ---------------------------------------------------------------------------
int floorDiv(int a, int b) {
    int q = a / b;
    if ((a % b != 0) && ((a < 0) != (b < 0))) --q;
    return q;
}

void generateStart(StructureContext& context, View& v,
                   const Box& clip, int chunkX, int chunkZ,
                   ShaftType type, Random& rng) {
    (void)context;
    // Java: new MineshaftRoom(0, random, (x << 4) + 2, (z << 4) + 2, type)
    // — constructor arg evaluation order: maxX, maxY, maxZ randoms.
    std::vector<Piece> pieces;
    Piece room;
    room.kind = PieceKind::Room;
    room.depth = 0;
    room.type = type;
    const int rx = chunkX * 16 + 2;
    const int rz = chunkZ * 16 + 2;
    room.box.minX = rx;
    room.box.minY = 50;
    room.box.minZ = rz;
    room.box.maxX = rx + 7 + rng.nextInt(6);
    room.box.maxY = 54 + rng.nextInt(6);
    room.box.maxZ = rz + 7 + rng.nextInt(6);
    pieces.push_back(room);
    addChildren(pieces, rng, 0);

    // Stamp every piece in list order (Java iterates children per chunk;
    // our volume clip plays the role of the chunk BlockBox). All pieces
    // of a start share the shaft type, so blocks resolve once.
    const ShaftBlocks b = resolveBlocks(pieces.front().type);
    for (Piece& p : pieces) {
        switch (p.kind) {
            case PieceKind::Room: generateRoom(v, clip, p, rng, b); break;
            case PieceKind::Corridor: generateCorridor(v, clip, p, rng, b); break;
            case PieceKind::Crossing: generateCrossing(v, clip, p, rng, b); break;
            case PieceKind::Stairs: generateStairs(v, clip, p, rng, b); break;
        }
    }
}

} // namespace

void MineshaftGenerator::generate(StructureContext& context) {
    View v{context};
    v.air = static_cast<std::uint16_t>(block::BlockId::AIR);

    // The snapshot volume is the clip box (Java's per-chunk BlockBox).
    const Box clip{context.originX, context.minY, context.originZ,
                   context.originX + context.width - 1,
                   context.minY + context.height - 1,
                   context.originZ + context.depth - 1};

    // Java getRadius() = 8 chunks — pieces can reach ~80 blocks from the
    // start chunk, so scan starts up to 8 chunks outside the volume.
    const int margin = 8 * 16;
    const int minCX = floorDiv(context.originX - margin, 16);
    const int maxCX = floorDiv(context.originX + context.width - 1 + margin, 16);
    const int minCZ = floorDiv(context.originZ - margin, 16);
    const int maxCZ = floorDiv(context.originZ + context.depth - 1 + margin, 16);

    for (int cz = minCZ; cz <= maxCZ; ++cz) {
        for (int cx = minCX; cx <= maxCX; ++cx) {
            // MineshaftFeature.shouldStartAt: biome feature check +
            // probability 0.004 on a structure-seeded ChunkRandom.
            const gen::BiomeDefinition& biome =
                context.biomeAt(cx * 16 + 9, cz * 16 + 9);
            const ShaftType type =
                biome.name.find("badlands") != std::string::npos
                    ? ShaftType::Mesa
                    : ShaftType::Normal;

            gen::ChunkRandom check;
            check.setStructureSeed(context.worldSeed, cx, cz);
            if (check.nextDouble() >= 0.004) continue;

            // Java: StructureStart creates a fresh ChunkRandom with the
            // same structure seed for piece generation.
            gen::ChunkRandom rng;
            rng.setStructureSeed(context.worldSeed, cx, cz);
            generateStart(context, v, clip, cx, cz, type, rng);
        }
    }
}

} // namespace world::structure
