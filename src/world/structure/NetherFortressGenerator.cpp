// Faithful port of Java's NetherFortressGenerator (1.15): a Start
// BridgeCrossing at a fixed y=64 platform grows a weighted-random graph
// of 13 piece types (bridges, corridors, crossings, turns, stairs,
// platforms, exits) chained up to ~112 blocks out, then the whole
// structure is shifted so its top sits in Java's 48..70 band.
//
// Placement matches NetherFortressFeature.shouldStartAt: per 16-chunk
// region a seeded roll gives a 1/3 chance and a start chunk at
// region*16 + 4 + rand(8) on each axis.

#include "world/structure/NetherFortressGenerator.h"
#include "world/structure/StructureContext.h"
#include "world/ChestLoot.h"
#include "block/Blocks.h"
#include "util/Random.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace world::structure {
namespace {

using block::BlockId;

// Java Direction.Type.HORIZONTAL order: [north, east, south, west].
enum class FDir : int { North = 0, East = 1, South = 2, West = 3 };

struct FBox {
    int minX, minY, minZ, maxX, maxY, maxZ;
    bool intersects(const FBox& o) const {
        return maxX >= o.minX && minX <= o.maxX && maxZ >= o.minZ &&
               minZ <= o.maxZ && maxY >= o.minY && minY <= o.maxY;
    }
};

// Java BlockBox.rotated.
FBox rotatedBox(int x, int y, int z, int ox, int oy, int oz,
                int sx, int sy, int sz, FDir d) {
    switch (d) {
    case FDir::North:
        return {x + ox, y + oy, z - sz + 1 + oz,
                x + sx - 1 + ox, y + sy - 1 + oy, z + oz};
    case FDir::West:
        return {x - sz + 1 + oz, y + oy, z + ox,
                x + oz, y + sy - 1 + oy, z + sx - 1 + ox};
    case FDir::East:
        return {x + oz, y + oy, z + ox,
                x + sz - 1 + oz, y + sy - 1 + oy, z + sx - 1 + ox};
    case FDir::South:
    default:
        return {x + ox, y + oy, z + oz,
                x + sx - 1 + ox, y + sy - 1 + oy, z + sz - 1 + oz};
    }
}

enum class PType : std::uint8_t {
    Bridge, BridgeCrossing, BridgeSmallCrossing, BridgeStairs,
    BridgePlatform, CorridorExit, SmallCorridor, CorridorLeftTurn,
    CorridorRightTurn, CorridorCrossing, CorridorStairs,
    CorridorBalcony, CorridorNetherWartsRoom, BridgeEnd
};

struct Piece {
    PType type;
    FBox box;
    FDir dir;
    int depth;
    bool hasChest = false;
    int endSeed = 0;
};

struct PieceKind {
    PType type;
    int weight;
    int maxCount;      // 0 = unlimited
    bool allowRepeat;  // field_14500
};

// Java field_14494 / field_14493.
const PieceKind kBridgeKinds[] = {
    {PType::Bridge, 30, 0, true},
    {PType::BridgeCrossing, 10, 4, false},
    {PType::BridgeSmallCrossing, 10, 4, false},
    {PType::BridgeStairs, 10, 3, false},
    {PType::BridgePlatform, 5, 2, false},
    {PType::CorridorExit, 5, 1, false},
};
const PieceKind kCorridorKinds[] = {
    {PType::SmallCorridor, 25, 0, true},
    {PType::CorridorCrossing, 15, 5, false},
    {PType::CorridorRightTurn, 5, 10, false},
    {PType::CorridorLeftTurn, 5, 10, false},
    {PType::CorridorStairs, 10, 3, true},
    {PType::CorridorBalcony, 7, 2, false},
    {PType::CorridorNetherWartsRoom, 5, 2, false},
};

struct Vol {
    StructureContext& c;
    void set(int wx, int wy, int wz, std::uint16_t id) {
        const int lx = wx - c.originX, lz = wz - c.originZ;
        if (lx < 0 || lx >= c.width || lz < 0 || lz >= c.depth) return;
        if (wy < c.minY || wy >= c.minY + c.height) return;
        c.blocks[(static_cast<std::size_t>(wy - c.minY) * c.depth + lz) *
                     c.width + lx] = id;
    }
    std::uint16_t get(int wx, int wy, int wz) const {
        const int lx = wx - c.originX, lz = wz - c.originZ;
        if (lx < 0 || lx >= c.width || lz < 0 || lz >= c.depth) return 0;
        if (wy < c.minY || wy >= c.minY + c.height) return 0;
        return c.blocks[(static_cast<std::size_t>(wy - c.minY) * c.depth +
                         lz) * c.width + lx];
    }
    bool inChunk(int wx, int wy, int wz) const {
        const int lx = wx - c.originX, lz = wz - c.originZ;
        return lx >= 0 && lx < c.width && lz >= 0 && lz < c.depth &&
               wy >= c.minY && wy < c.minY + c.height;
    }
};

// Cached block-state ids for one generate() pass.
struct FB {
    std::uint16_t air = 0;
    std::uint16_t brick = 0;
    std::uint16_t soulSand = 0;
    std::uint16_t wart = 0;
    std::uint16_t lava = 0;
    std::uint16_t chest = 0;
    std::uint16_t spawner = 0;
    // fence[bits n|e|s|w <<0..3]
    std::uint16_t fence[16] = {};
    std::uint16_t stair[4] = {};  // facing north/east/south/west
};

std::uint16_t sid(const std::string& name) {
    return static_cast<std::uint16_t>(block::Blocks::getId(name));
}
std::uint16_t stateId(const std::string& name,
                      const std::unordered_map<std::string, std::string>& p) {
    return static_cast<std::uint16_t>(block::Blocks::stateId(name, p));
}

FB makeBlocks() {
    FB b;
    b.brick = sid("minecraft:nether_bricks");
    b.soulSand = sid("minecraft:soul_sand");
    b.wart = sid("minecraft:nether_wart");
    b.lava = sid("minecraft:lava");
    b.chest = sid("minecraft:chest");
    b.spawner = sid("minecraft:spawner");
    for (int m = 0; m < 16; ++m) {
        std::unordered_map<std::string, std::string> p;
        if (m & 1) p["north"] = "true"; else p["north"] = "false";
        if (m & 2) p["east"] = "true"; else p["east"] = "false";
        if (m & 4) p["south"] = "true"; else p["south"] = "false";
        if (m & 8) p["west"] = "true"; else p["west"] = "false";
        b.fence[m] = stateId("minecraft:nether_brick_fence", p);
    }
    static const char* kDir[] = {"north", "east", "south", "west"};
    for (int i = 0; i < 4; ++i)
        b.stair[i] = stateId("minecraft:nether_brick_stairs",
                             {{"facing", kDir[i]}, {"half", "bottom"},
                              {"shape", "straight"}});
    return b;
}

// ---- StructurePiece transform helpers ---------------------------------

int applyX(const Piece& p, int x, int z) {
    switch (p.dir) {
    case FDir::West: return p.box.maxX - z;
    case FDir::East: return p.box.minX + z;
    default: return p.box.minX + x;
    }
}
int applyY(const Piece& p, int y) { return p.box.minY + y; }
int applyZ(const Piece& p, int x, int z) {
    switch (p.dir) {
    case FDir::North: return p.box.maxZ - z;
    case FDir::South: return p.box.minZ + z;
    default: return p.box.minZ + x;
    }
}

void addBlock(Vol& v, const Piece& p, int x, int y, int z,
              std::uint16_t id) {
    v.set(applyX(p, x, z), applyY(p, y), applyZ(p, x, z), id);
}

// Java fillWithOutline(shell on faces, inner inside; replaceBlocks=false).
void fill(Vol& v, const Piece& p, int x0, int y0, int z0,
          int x1, int y1, int z1,
          std::uint16_t shell, std::uint16_t inner) {
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            for (int z = z0; z <= z1; ++z) {
                const bool face = y == y0 || y == y1 || x == x0 || x == x1 ||
                                  z == z0 || z == z1;
                addBlock(v, p, x, y, z, face ? shell : inner);
            }
}

// Java method_14936: pillar of bricks downward while air/liquid, y > 1.
void support(Vol& v, const Piece& p, int x, int y, int z) {
    static const std::uint16_t kBrick = sid("minecraft:nether_bricks");
    static const std::uint16_t kWater = sid("minecraft:water");
    static const std::uint16_t kLava = sid("minecraft:lava");
    const int wx = applyX(p, x, z);
    int wy = applyY(p, y);
    const int wz = applyZ(p, x, z);
    if (!v.inChunk(wx, wy, wz)) return;
    while (wy > 1) {
        const std::uint16_t cur = v.get(wx, wy, wz);
        const bool open = cur == 0 || cur == kWater || cur == kLava;
        if (!open) break;
        v.set(wx, wy, wz, kBrick);
        --wy;
    }
}

// Java addChest: plain chest block (no block-entity loot in this engine).
void addChest(Vol& v, const Piece& p, int x, int y, int z,
              const FB& fb) {
    addBlock(v, p, x, y, z, fb.chest);
    ChestLoot::record(v.c.dimension, applyX(p, x, z), applyY(p, y),
                      applyZ(p, x, z), "chests/nether_bridge", v.c.worldSeed);
}

// ---- Piece.generate bodies (1:1 translations) --------------------------

void genBridge(Vol& v, const Piece& p, const FB& b) {
    fill(v, p, 0, 3, 0, 4, 4, 18, b.brick, b.brick);
    fill(v, p, 1, 5, 0, 3, 7, 18, b.air, b.air);
    fill(v, p, 0, 5, 0, 0, 5, 18, b.brick, b.brick);
    fill(v, p, 4, 5, 0, 4, 5, 18, b.brick, b.brick);
    fill(v, p, 0, 2, 0, 4, 2, 5, b.brick, b.brick);
    fill(v, p, 0, 2, 13, 4, 2, 18, b.brick, b.brick);
    fill(v, p, 0, 0, 0, 4, 1, 3, b.brick, b.brick);
    fill(v, p, 0, 0, 15, 4, 1, 18, b.brick, b.brick);
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 2; ++j) {
            support(v, p, i, -1, j);
            support(v, p, i, -1, 18 - j);
        }
    const std::uint16_t ns = b.fence[0b0101];   // N+S
    const std::uint16_t nse = b.fence[0b0111];  // N+S+E
    const std::uint16_t nsw = b.fence[0b1101];  // N+S+W
    fill(v, p, 0, 1, 1, 0, 4, 1, nse, nse);
    fill(v, p, 0, 3, 4, 0, 4, 4, nse, nse);
    fill(v, p, 0, 3, 14, 0, 4, 14, nse, nse);
    fill(v, p, 0, 1, 17, 0, 4, 17, nse, nse);
    fill(v, p, 4, 1, 1, 4, 4, 1, nsw, nsw);
    fill(v, p, 4, 3, 4, 4, 4, 4, nsw, nsw);
    fill(v, p, 4, 3, 14, 4, 4, 14, nsw, nsw);
    fill(v, p, 4, 1, 17, 4, 4, 17, nsw, nsw);
    (void)ns;
}

void genBridgeCrossing(Vol& v, const Piece& p, const FB& b) {
    fill(v, p, 7, 3, 0, 11, 4, 18, b.brick, b.brick);
    fill(v, p, 0, 3, 7, 18, 4, 11, b.brick, b.brick);
    fill(v, p, 8, 5, 0, 10, 7, 18, b.air, b.air);
    fill(v, p, 0, 5, 8, 18, 7, 10, b.air, b.air);
    fill(v, p, 7, 5, 0, 7, 5, 7, b.brick, b.brick);
    fill(v, p, 7, 5, 11, 7, 5, 18, b.brick, b.brick);
    fill(v, p, 11, 5, 0, 11, 5, 7, b.brick, b.brick);
    fill(v, p, 11, 5, 11, 11, 5, 18, b.brick, b.brick);
    fill(v, p, 0, 5, 7, 7, 5, 7, b.brick, b.brick);
    fill(v, p, 11, 5, 7, 18, 5, 7, b.brick, b.brick);
    fill(v, p, 0, 5, 11, 7, 5, 11, b.brick, b.brick);
    fill(v, p, 11, 5, 11, 18, 5, 11, b.brick, b.brick);
    fill(v, p, 7, 2, 0, 11, 2, 5, b.brick, b.brick);
    fill(v, p, 7, 2, 13, 11, 2, 18, b.brick, b.brick);
    fill(v, p, 7, 0, 0, 11, 1, 3, b.brick, b.brick);
    fill(v, p, 7, 0, 15, 11, 1, 18, b.brick, b.brick);
    for (int i = 7; i <= 11; ++i)
        for (int j = 0; j <= 2; ++j) {
            support(v, p, i, -1, j);
            support(v, p, i, -1, 18 - j);
        }
    fill(v, p, 0, 2, 7, 5, 2, 11, b.brick, b.brick);
    fill(v, p, 13, 2, 7, 18, 2, 11, b.brick, b.brick);
    fill(v, p, 0, 0, 7, 3, 1, 11, b.brick, b.brick);
    fill(v, p, 15, 0, 7, 18, 1, 11, b.brick, b.brick);
    for (int i = 0; i <= 2; ++i)
        for (int j = 7; j <= 11; ++j) {
            support(v, p, i, -1, j);
            support(v, p, 18 - i, -1, j);
        }
}

void genBridgeSmallCrossing(Vol& v, const Piece& p, const FB& b) {
    fill(v, p, 0, 0, 0, 6, 1, 6, b.brick, b.brick);
    fill(v, p, 0, 2, 0, 6, 7, 6, b.air, b.air);
    fill(v, p, 0, 2, 0, 1, 6, 0, b.brick, b.brick);
    fill(v, p, 0, 2, 6, 1, 6, 6, b.brick, b.brick);
    fill(v, p, 5, 2, 0, 6, 6, 0, b.brick, b.brick);
    fill(v, p, 5, 2, 6, 6, 6, 6, b.brick, b.brick);
    fill(v, p, 0, 2, 0, 0, 6, 1, b.brick, b.brick);
    fill(v, p, 0, 2, 5, 0, 6, 6, b.brick, b.brick);
    fill(v, p, 6, 2, 0, 6, 6, 1, b.brick, b.brick);
    fill(v, p, 6, 2, 5, 6, 6, 6, b.brick, b.brick);
    const std::uint16_t we = b.fence[0b1010];  // W+E
    const std::uint16_t ns = b.fence[0b0101];  // N+S
    fill(v, p, 2, 6, 0, 4, 6, 0, b.brick, b.brick);
    fill(v, p, 2, 5, 0, 4, 5, 0, we, we);
    fill(v, p, 2, 6, 6, 4, 6, 6, b.brick, b.brick);
    fill(v, p, 2, 5, 6, 4, 5, 6, we, we);
    fill(v, p, 0, 6, 2, 0, 6, 4, b.brick, b.brick);
    fill(v, p, 0, 5, 2, 0, 5, 4, ns, ns);
    fill(v, p, 6, 6, 2, 6, 6, 4, b.brick, b.brick);
    fill(v, p, 6, 5, 2, 6, 5, 4, ns, ns);
    for (int i = 0; i <= 6; ++i)
        for (int j = 0; j <= 6; ++j) support(v, p, i, -1, j);
}

void genBridgeStairs(Vol& v, const Piece& p, const FB& b) {
    fill(v, p, 0, 0, 0, 6, 1, 6, b.brick, b.brick);
    fill(v, p, 0, 2, 0, 6, 10, 6, b.air, b.air);
    fill(v, p, 0, 2, 0, 1, 8, 0, b.brick, b.brick);
    fill(v, p, 5, 2, 0, 6, 8, 0, b.brick, b.brick);
    fill(v, p, 0, 2, 1, 0, 8, 6, b.brick, b.brick);
    fill(v, p, 6, 2, 1, 6, 8, 6, b.brick, b.brick);
    fill(v, p, 1, 2, 6, 5, 8, 6, b.brick, b.brick);
    const std::uint16_t ns = b.fence[0b0101];
    fill(v, p, 0, 3, 2, 0, 5, 4, ns, ns);
    fill(v, p, 6, 3, 2, 6, 5, 2, ns, ns);
    fill(v, p, 6, 3, 4, 6, 5, 4, ns, ns);
    addBlock(v, p, 5, 2, 5, b.brick);
    fill(v, p, 4, 2, 5, 4, 3, 5, b.brick, b.brick);
    fill(v, p, 3, 2, 5, 3, 4, 5, b.brick, b.brick);
    fill(v, p, 2, 2, 5, 2, 5, 5, b.brick, b.brick);
    fill(v, p, 1, 2, 5, 1, 6, 5, b.brick, b.brick);
    fill(v, p, 1, 7, 1, 5, 7, 4, b.brick, b.brick);
    fill(v, p, 6, 8, 2, 6, 8, 4, b.air, b.air);
    fill(v, p, 2, 6, 0, 4, 8, 0, b.brick, b.brick);
    const std::uint16_t we = b.fence[0b1010];
    fill(v, p, 2, 5, 0, 4, 5, 0, we, we);
    for (int i = 0; i <= 6; ++i)
        for (int j = 0; j <= 6; ++j) support(v, p, i, -1, j);
}

void genBridgePlatform(Vol& v, const Piece& p, const FB& b) {
    fill(v, p, 0, 2, 0, 6, 7, 7, b.air, b.air);
    fill(v, p, 1, 0, 0, 5, 1, 7, b.brick, b.brick);
    fill(v, p, 1, 2, 1, 5, 2, 7, b.brick, b.brick);
    fill(v, p, 1, 3, 2, 5, 3, 7, b.brick, b.brick);
    fill(v, p, 1, 4, 3, 5, 4, 7, b.brick, b.brick);
    fill(v, p, 1, 2, 0, 1, 4, 2, b.brick, b.brick);
    fill(v, p, 5, 2, 0, 5, 4, 2, b.brick, b.brick);
    fill(v, p, 1, 5, 2, 1, 5, 3, b.brick, b.brick);
    fill(v, p, 5, 5, 2, 5, 5, 3, b.brick, b.brick);
    fill(v, p, 0, 5, 3, 0, 5, 8, b.brick, b.brick);
    fill(v, p, 6, 5, 3, 6, 5, 8, b.brick, b.brick);
    fill(v, p, 1, 5, 8, 5, 5, 8, b.brick, b.brick);
    const std::uint16_t we = b.fence[0b1010];
    const std::uint16_t ns = b.fence[0b0101];
    addBlock(v, p, 1, 6, 3, b.fence[0b1000]);  // W
    addBlock(v, p, 5, 6, 3, b.fence[0b0010]);  // E
    addBlock(v, p, 0, 6, 3, b.fence[0b0011]);  // E+N
    addBlock(v, p, 6, 6, 3, b.fence[0b1001]);  // W+N
    fill(v, p, 0, 6, 4, 0, 6, 7, ns, ns);
    fill(v, p, 6, 6, 4, 6, 6, 7, ns, ns);
    addBlock(v, p, 0, 6, 8, b.fence[0b0110]);  // E+S
    addBlock(v, p, 6, 6, 8, b.fence[0b1100]);  // W+S
    fill(v, p, 1, 6, 8, 5, 6, 8, we, we);
    addBlock(v, p, 1, 7, 8, b.fence[0b0010]);  // E
    fill(v, p, 2, 7, 8, 4, 7, 8, we, we);
    addBlock(v, p, 5, 7, 8, b.fence[0b1000]);  // W
    addBlock(v, p, 2, 8, 8, b.fence[0b0010]);  // E
    addBlock(v, p, 3, 8, 8, we);
    addBlock(v, p, 4, 8, 8, b.fence[0b1000]);  // W
    // Java places a blaze spawner here — our spawner block carries the
    // mob in its "mob" state (Java uses spawner block-entity NBT).
    {
        const int sx = applyX(p, 3, 5), sy = applyY(p, 5), sz = applyZ(p, 3, 5);
        v.set(sx, sy, sz, stateId("minecraft:spawner", {{"mob", "blaze"}}));
    }
    for (int i = 0; i <= 6; ++i)
        for (int j = 0; j <= 6; ++j) support(v, p, i, -1, j);
}

void genCorridorExit(Vol& v, const Piece& p, const FB& b) {
    // Shared 13x13 tower shell (same as NetherWartsRoom minus wart parts).
    fill(v, p, 0, 3, 0, 12, 4, 12, b.brick, b.brick);
    fill(v, p, 0, 5, 0, 12, 13, 12, b.air, b.air);
    fill(v, p, 0, 5, 0, 1, 12, 12, b.brick, b.brick);
    fill(v, p, 11, 5, 0, 12, 12, 12, b.brick, b.brick);
    fill(v, p, 2, 5, 11, 4, 12, 12, b.brick, b.brick);
    fill(v, p, 8, 5, 11, 10, 12, 12, b.brick, b.brick);
    fill(v, p, 5, 9, 11, 7, 12, 12, b.brick, b.brick);
    fill(v, p, 2, 5, 0, 4, 12, 1, b.brick, b.brick);
    fill(v, p, 8, 5, 0, 10, 12, 1, b.brick, b.brick);
    fill(v, p, 5, 9, 0, 7, 12, 1, b.brick, b.brick);
    fill(v, p, 2, 11, 2, 10, 12, 10, b.brick, b.brick);
    fill(v, p, 5, 8, 0, 7, 8, 0, b.fence[0], b.fence[0]);
    const std::uint16_t we = b.fence[0b1010];
    const std::uint16_t ns = b.fence[0b0101];
    for (int i = 1; i <= 11; i += 2) {
        fill(v, p, i, 10, 0, i, 11, 0, we, we);
        fill(v, p, i, 10, 12, i, 11, 12, we, we);
        fill(v, p, 0, 10, i, 0, 11, i, ns, ns);
        fill(v, p, 12, 10, i, 12, 11, i, ns, ns);
        addBlock(v, p, i, 13, 0, b.brick);
        addBlock(v, p, i, 13, 12, b.brick);
        addBlock(v, p, 0, 13, i, b.brick);
        addBlock(v, p, 12, 13, i, b.brick);
        if (i == 11) continue;
        addBlock(v, p, i + 1, 13, 0, we);
        addBlock(v, p, i + 1, 13, 12, we);
        addBlock(v, p, 0, 13, i + 1, ns);
        addBlock(v, p, 12, 13, i + 1, ns);
    }
    addBlock(v, p, 0, 13, 0, b.fence[0b0011]);  // N+E
    addBlock(v, p, 0, 13, 12, b.fence[0b0110]); // S+E
    addBlock(v, p, 12, 13, 12, b.fence[0b1100]); // S+W
    addBlock(v, p, 12, 13, 0, b.fence[0b1001]); // N+W
    for (int i = 3; i <= 9; i += 2) {
        fill(v, p, 1, 7, i, 1, 8, i, b.fence[0b1101], b.fence[0b1101]); // N+S+W
        fill(v, p, 11, 7, i, 11, 8, i, b.fence[0b0111], b.fence[0b0111]); // N+S+E
    }
    fill(v, p, 4, 2, 0, 8, 2, 12, b.brick, b.brick);
    fill(v, p, 0, 2, 4, 12, 2, 8, b.brick, b.brick);
    fill(v, p, 4, 0, 0, 8, 1, 3, b.brick, b.brick);
    fill(v, p, 4, 0, 9, 8, 1, 12, b.brick, b.brick);
    fill(v, p, 0, 0, 4, 3, 1, 8, b.brick, b.brick);
    fill(v, p, 9, 0, 4, 12, 1, 8, b.brick, b.brick);
    for (int i = 4; i <= 8; ++i)
        for (int j = 0; j <= 2; ++j) {
            support(v, p, i, -1, j);
            support(v, p, i, -1, 12 - j);
        }
    for (int i = 0; i <= 2; ++i)
        for (int j = 4; j <= 8; ++j) {
            support(v, p, i, -1, j);
            support(v, p, 12 - i, -1, j);
        }
    fill(v, p, 5, 5, 5, 7, 5, 7, b.brick, b.brick);
    fill(v, p, 6, 1, 6, 6, 4, 6, b.air, b.air);
    addBlock(v, p, 6, 0, 6, b.brick);
    addBlock(v, p, 6, 5, 6, b.lava);
}

void genBridgeEnd(Vol& v, const Piece& p, const FB& b) {
    Random rng2(p.endSeed);
    for (int i = 0; i <= 4; ++i)
        for (int j = 3; j <= 4; ++j) {
            const int k = rng2.nextInt(8);
            fill(v, p, i, j, 0, i, j, k, b.brick, b.brick);
        }
    int i = rng2.nextInt(8);
    fill(v, p, 0, 5, 0, 0, 5, i, b.brick, b.brick);
    i = rng2.nextInt(8);
    fill(v, p, 4, 5, 0, 4, 5, i, b.brick, b.brick);
    for (i = 0; i <= 4; ++i) {
        const int j = rng2.nextInt(5);
        fill(v, p, i, 2, 0, i, 2, j, b.brick, b.brick);
    }
    for (i = 0; i <= 4; ++i)
        for (int j = 0; j <= 1; ++j) {
            const int k = rng2.nextInt(3);
            fill(v, p, i, j, 0, i, j, k, b.brick, b.brick);
        }
}

void genSmallCorridor(Vol& v, const Piece& p, const FB& b) {
    fill(v, p, 0, 0, 0, 4, 1, 4, b.brick, b.brick);
    fill(v, p, 0, 2, 0, 4, 5, 4, b.air, b.air);
    fill(v, p, 0, 2, 0, 0, 5, 4, b.brick, b.brick);
    fill(v, p, 4, 2, 0, 4, 5, 4, b.brick, b.brick);
    const std::uint16_t ns = b.fence[0b0101];
    fill(v, p, 0, 3, 1, 0, 4, 1, ns, ns);
    fill(v, p, 0, 3, 3, 0, 4, 3, ns, ns);
    fill(v, p, 4, 3, 1, 4, 4, 1, ns, ns);
    fill(v, p, 4, 3, 3, 4, 4, 3, ns, ns);
    fill(v, p, 0, 6, 0, 4, 6, 4, b.brick, b.brick);
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 4; ++j) support(v, p, i, -1, j);
}

void genCorridorLeftTurn(Vol& v, const Piece& p, const FB& b) {
    fill(v, p, 0, 0, 0, 4, 1, 4, b.brick, b.brick);
    fill(v, p, 0, 2, 0, 4, 5, 4, b.air, b.air);
    const std::uint16_t we = b.fence[0b1010];
    const std::uint16_t ns = b.fence[0b0101];
    fill(v, p, 4, 2, 0, 4, 5, 4, b.brick, b.brick);
    fill(v, p, 4, 3, 1, 4, 4, 1, ns, ns);
    fill(v, p, 4, 3, 3, 4, 4, 3, ns, ns);
    fill(v, p, 0, 2, 0, 0, 5, 0, b.brick, b.brick);
    fill(v, p, 0, 2, 4, 3, 5, 4, b.brick, b.brick);
    fill(v, p, 1, 3, 4, 1, 4, 4, we, we);
    fill(v, p, 3, 3, 4, 3, 4, 4, we, we);
    if (p.hasChest) {
        const int cx = applyX(p, 3, 3), cy = applyY(p, 2), cz = applyZ(p, 3, 3);
        if (v.inChunk(cx, cy, cz)) {
            // hasChest consumed at construction in Java; we stamp once.
            addChest(v, p, 3, 2, 3, b);
        }
    }
    fill(v, p, 0, 6, 0, 4, 6, 4, b.brick, b.brick);
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 4; ++j) support(v, p, i, -1, j);
}

void genCorridorRightTurn(Vol& v, const Piece& p, const FB& b) {
    fill(v, p, 0, 0, 0, 4, 1, 4, b.brick, b.brick);
    fill(v, p, 0, 2, 0, 4, 5, 4, b.air, b.air);
    const std::uint16_t we = b.fence[0b1010];
    const std::uint16_t ns = b.fence[0b0101];
    fill(v, p, 0, 2, 0, 0, 5, 4, b.brick, b.brick);
    fill(v, p, 0, 3, 1, 0, 4, 1, ns, ns);
    fill(v, p, 0, 3, 3, 0, 4, 3, ns, ns);
    fill(v, p, 4, 2, 0, 4, 5, 0, b.brick, b.brick);
    fill(v, p, 1, 2, 4, 4, 5, 4, b.brick, b.brick);
    fill(v, p, 1, 3, 4, 1, 4, 4, we, we);
    fill(v, p, 3, 3, 4, 3, 4, 4, we, we);
    if (p.hasChest) {
        const int cx = applyX(p, 1, 3), cy = applyY(p, 2), cz = applyZ(p, 1, 3);
        if (v.inChunk(cx, cy, cz)) addChest(v, p, 1, 2, 3, b);
    }
    fill(v, p, 0, 6, 0, 4, 6, 4, b.brick, b.brick);
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 4; ++j) support(v, p, i, -1, j);
}

void genCorridorCrossing(Vol& v, const Piece& p, const FB& b) {
    fill(v, p, 0, 0, 0, 4, 1, 4, b.brick, b.brick);
    fill(v, p, 0, 2, 0, 4, 5, 4, b.air, b.air);
    fill(v, p, 0, 2, 0, 0, 5, 0, b.brick, b.brick);
    fill(v, p, 4, 2, 0, 4, 5, 0, b.brick, b.brick);
    fill(v, p, 0, 2, 4, 0, 5, 4, b.brick, b.brick);
    fill(v, p, 4, 2, 4, 4, 5, 4, b.brick, b.brick);
    fill(v, p, 0, 6, 0, 4, 6, 4, b.brick, b.brick);
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 4; ++j) support(v, p, i, -1, j);
}

void genCorridorStairs(Vol& v, const Piece& p, const FB& b) {
    const std::uint16_t stairS = b.stair[2];
    const std::uint16_t ns = b.fence[0b0101];
    for (int i = 0; i <= 9; ++i) {
        const int j = std::max(1, 7 - i);
        const int k = std::min(std::max(j + 5, 14 - i), 13);
        const int l = i;
        fill(v, p, 0, 0, l, 4, j, l, b.brick, b.brick);
        fill(v, p, 1, j + 1, l, 3, k - 1, l, b.air, b.air);
        if (i <= 6) {
            addBlock(v, p, 1, j + 1, l, stairS);
            addBlock(v, p, 2, j + 1, l, stairS);
            addBlock(v, p, 3, j + 1, l, stairS);
        }
        fill(v, p, 0, k, l, 4, k, l, b.brick, b.brick);
        fill(v, p, 0, j + 1, l, 0, k - 1, l, b.brick, b.brick);
        fill(v, p, 4, j + 1, l, 4, k - 1, l, b.brick, b.brick);
        if ((i & 1) == 0) {
            fill(v, p, 0, j + 2, l, 0, j + 3, l, ns, ns);
            fill(v, p, 4, j + 2, l, 4, j + 3, l, ns, ns);
        }
        for (int m = 0; m <= 4; ++m) support(v, p, m, -1, l);
    }
}

void genCorridorBalcony(Vol& v, const Piece& p, const FB& b) {
    const std::uint16_t ns = b.fence[0b0101];
    const std::uint16_t we = b.fence[0b1010];
    fill(v, p, 0, 0, 0, 8, 1, 8, b.brick, b.brick);
    fill(v, p, 0, 2, 0, 8, 5, 8, b.air, b.air);
    fill(v, p, 0, 6, 0, 8, 6, 5, b.brick, b.brick);
    fill(v, p, 0, 2, 0, 2, 5, 0, b.brick, b.brick);
    fill(v, p, 6, 2, 0, 8, 5, 0, b.brick, b.brick);
    fill(v, p, 1, 3, 0, 1, 4, 0, we, we);
    fill(v, p, 7, 3, 0, 7, 4, 0, we, we);
    fill(v, p, 0, 2, 4, 8, 2, 8, b.brick, b.brick);
    fill(v, p, 1, 1, 4, 2, 2, 4, b.air, b.air);
    fill(v, p, 6, 1, 4, 7, 2, 4, b.air, b.air);
    fill(v, p, 1, 3, 8, 7, 3, 8, we, we);
    addBlock(v, p, 0, 3, 8, b.fence[0b0110]);  // E+S
    addBlock(v, p, 8, 3, 8, b.fence[0b1100]);  // W+S
    fill(v, p, 0, 3, 6, 0, 3, 7, ns, ns);
    fill(v, p, 8, 3, 6, 8, 3, 7, ns, ns);
    fill(v, p, 0, 3, 4, 0, 5, 5, b.brick, b.brick);
    fill(v, p, 8, 3, 4, 8, 5, 5, b.brick, b.brick);
    fill(v, p, 1, 3, 5, 2, 5, 5, b.brick, b.brick);
    fill(v, p, 6, 3, 5, 7, 5, 5, b.brick, b.brick);
    fill(v, p, 1, 4, 5, 1, 5, 5, we, we);
    fill(v, p, 7, 4, 5, 7, 5, 5, we, we);
    for (int i = 0; i <= 5; ++i)
        for (int j = 0; j <= 8; ++j) support(v, p, j, -1, i);
}

void genNetherWartsRoom(Vol& v, const Piece& p, const FB& b) {
    const std::uint16_t we = b.fence[0b1010];
    const std::uint16_t ns = b.fence[0b0101];
    const std::uint16_t nsw = b.fence[0b1101];  // N+S+W
    const std::uint16_t nse = b.fence[0b0111];  // N+S+E
    const std::uint16_t stairN = b.stair[0];
    const std::uint16_t stairE = b.stair[1];
    const std::uint16_t stairW = b.stair[3];
    fill(v, p, 0, 3, 0, 12, 4, 12, b.brick, b.brick);
    fill(v, p, 0, 5, 0, 12, 13, 12, b.air, b.air);
    fill(v, p, 0, 5, 0, 1, 12, 12, b.brick, b.brick);
    fill(v, p, 11, 5, 0, 12, 12, 12, b.brick, b.brick);
    fill(v, p, 2, 5, 11, 4, 12, 12, b.brick, b.brick);
    fill(v, p, 8, 5, 11, 10, 12, 12, b.brick, b.brick);
    fill(v, p, 5, 9, 11, 7, 12, 12, b.brick, b.brick);
    fill(v, p, 2, 5, 0, 4, 12, 1, b.brick, b.brick);
    fill(v, p, 8, 5, 0, 10, 12, 1, b.brick, b.brick);
    fill(v, p, 5, 9, 0, 7, 12, 1, b.brick, b.brick);
    fill(v, p, 2, 11, 2, 10, 12, 10, b.brick, b.brick);
    for (int i = 1; i <= 11; i += 2) {
        fill(v, p, i, 10, 0, i, 11, 0, we, we);
        fill(v, p, i, 10, 12, i, 11, 12, we, we);
        fill(v, p, 0, 10, i, 0, 11, i, ns, ns);
        fill(v, p, 12, 10, i, 12, 11, i, ns, ns);
        addBlock(v, p, i, 13, 0, b.brick);
        addBlock(v, p, i, 13, 12, b.brick);
        addBlock(v, p, 0, 13, i, b.brick);
        addBlock(v, p, 12, 13, i, b.brick);
        if (i == 11) continue;
        addBlock(v, p, i + 1, 13, 0, we);
        addBlock(v, p, i + 1, 13, 12, we);
        addBlock(v, p, 0, 13, i + 1, ns);
        addBlock(v, p, 12, 13, i + 1, ns);
    }
    addBlock(v, p, 0, 13, 0, b.fence[0b0011]);   // N+E
    addBlock(v, p, 0, 13, 12, b.fence[0b0110]);  // S+E
    addBlock(v, p, 12, 13, 12, b.fence[0b1100]); // S+W
    addBlock(v, p, 12, 13, 0, b.fence[0b1001]);  // N+W
    for (int i = 3; i <= 9; i += 2) {
        fill(v, p, 1, 7, i, 1, 8, i, nsw, nsw);
        fill(v, p, 11, 7, i, 11, 8, i, nse, nse);
    }
    for (int j = 0; j <= 6; ++j) {
        const int k = j + 4;
        for (int l = 5; l <= 7; ++l) addBlock(v, p, l, 5 + j, k, stairN);
        if (k >= 5 && k <= 8)
            fill(v, p, 5, 5, k, 7, j + 4, k, b.brick, b.brick);
        else if (k >= 9 && k <= 10)
            fill(v, p, 5, 8, k, 7, j + 4, k, b.brick, b.brick);
        if (j >= 1) fill(v, p, 5, 6 + j, k, 7, 9 + j, k, b.air, b.air);
    }
    for (int j = 5; j <= 7; ++j) addBlock(v, p, j, 12, 11, stairN);
    fill(v, p, 5, 6, 7, 5, 7, 7, nse, nse);
    fill(v, p, 7, 6, 7, 7, 7, 7, nsw, nsw);
    fill(v, p, 5, 13, 12, 7, 13, 12, b.air, b.air);
    fill(v, p, 2, 5, 2, 3, 5, 3, b.brick, b.brick);
    fill(v, p, 2, 5, 9, 3, 5, 10, b.brick, b.brick);
    fill(v, p, 2, 5, 4, 2, 5, 8, b.brick, b.brick);
    fill(v, p, 9, 5, 2, 10, 5, 3, b.brick, b.brick);
    fill(v, p, 9, 5, 9, 10, 5, 10, b.brick, b.brick);
    fill(v, p, 10, 5, 4, 10, 5, 8, b.brick, b.brick);
    addBlock(v, p, 4, 5, 2, stairW);
    addBlock(v, p, 4, 5, 3, stairW);
    addBlock(v, p, 4, 5, 9, stairW);
    addBlock(v, p, 4, 5, 10, stairW);
    addBlock(v, p, 8, 5, 2, stairE);
    addBlock(v, p, 8, 5, 3, stairE);
    addBlock(v, p, 8, 5, 9, stairE);
    addBlock(v, p, 8, 5, 10, stairE);
    fill(v, p, 3, 4, 4, 4, 4, 8, b.soulSand, b.soulSand);
    fill(v, p, 8, 4, 4, 9, 4, 8, b.soulSand, b.soulSand);
    fill(v, p, 3, 5, 4, 4, 5, 8, b.wart, b.wart);
    fill(v, p, 8, 5, 4, 9, 5, 8, b.wart, b.wart);
    fill(v, p, 4, 2, 0, 8, 2, 12, b.brick, b.brick);
    fill(v, p, 0, 2, 4, 12, 2, 8, b.brick, b.brick);
    fill(v, p, 4, 0, 0, 8, 1, 3, b.brick, b.brick);
    fill(v, p, 4, 0, 9, 8, 1, 12, b.brick, b.brick);
    fill(v, p, 0, 0, 4, 3, 1, 8, b.brick, b.brick);
    fill(v, p, 9, 0, 4, 12, 1, 8, b.brick, b.brick);
    for (int l = 4; l <= 8; ++l)
        for (int m = 0; m <= 2; ++m) {
            support(v, p, l, -1, m);
            support(v, p, l, -1, 12 - m);
        }
    for (int l = 0; l <= 2; ++l)
        for (int m = 4; m <= 8; ++m) {
            support(v, p, l, -1, m);
            support(v, p, 12 - l, -1, m);
        }
}

void genPiece(Vol& v, const Piece& p, const FB& b) {
    switch (p.type) {
    case PType::Bridge: genBridge(v, p, b); break;
    case PType::BridgeCrossing: genBridgeCrossing(v, p, b); break;
    case PType::BridgeSmallCrossing: genBridgeSmallCrossing(v, p, b); break;
    case PType::BridgeStairs: genBridgeStairs(v, p, b); break;
    case PType::BridgePlatform: genBridgePlatform(v, p, b); break;
    case PType::CorridorExit: genCorridorExit(v, p, b); break;
    case PType::SmallCorridor: genSmallCorridor(v, p, b); break;
    case PType::CorridorLeftTurn: genCorridorLeftTurn(v, p, b); break;
    case PType::CorridorRightTurn: genCorridorRightTurn(v, p, b); break;
    case PType::CorridorCrossing: genCorridorCrossing(v, p, b); break;
    case PType::CorridorStairs: genCorridorStairs(v, p, b); break;
    case PType::CorridorBalcony: genCorridorBalcony(v, p, b); break;
    case PType::CorridorNetherWartsRoom: genNetherWartsRoom(v, p, b); break;
    case PType::BridgeEnd: genBridgeEnd(v, p, b); break;
    }
}

// ---- Piece graph construction (Java method_14809..14814) ----------------

struct Fortress {
    std::vector<Piece> children;
    std::vector<int> pending;      // indices into children
    PieceKind bridgeKinds[6];
    PieceKind corridorKinds[7];
    int bridgeUsed[6] = {};
    int corridorUsed[7] = {};
    // Java Start.field_14506: last spawned kind (null until first spawn).
    PType lastType = PType::Bridge;
    bool hasLastType = false;
};

bool collides(const Fortress& f, const FBox& box) {
    for (const Piece& p : f.children)
        if (p.box.intersects(box)) return true;
    return false;
}

// Rotated-box params per piece type (Java method_XXXXX statics).
FBox pieceBox(PType t, int x, int y, int z, FDir d) {
    switch (t) {
    case PType::Bridge:            return rotatedBox(x,y,z,-1,-3,0, 5,10,19,d);
    case PType::BridgeCrossing:    return rotatedBox(x,y,z,-8,-3,0,19,10,19,d);
    case PType::BridgeSmallCrossing:return rotatedBox(x,y,z,-2,0,0, 7,9,7,d);
    case PType::BridgeStairs:      return rotatedBox(x,y,z,-2,0,0, 7,11,7,d);
    case PType::BridgePlatform:    return rotatedBox(x,y,z,-2,0,0, 7,8,9,d);
    case PType::CorridorExit:      return rotatedBox(x,y,z,-5,-3,0,13,14,13,d);
    case PType::SmallCorridor:     return rotatedBox(x,y,z,-1,0,0, 5,7,5,d);
    case PType::CorridorLeftTurn:  return rotatedBox(x,y,z,-1,0,0, 5,7,5,d);
    case PType::CorridorRightTurn: return rotatedBox(x,y,z,-1,0,0, 5,7,5,d);
    case PType::CorridorCrossing:  return rotatedBox(x,y,z,-1,0,0, 5,7,5,d);
    case PType::CorridorStairs:    return rotatedBox(x,y,z,-1,-7,0, 5,14,10,d);
    case PType::CorridorBalcony:   return rotatedBox(x,y,z,-3,0,0, 9,7,9,d);
    case PType::CorridorNetherWartsRoom:return rotatedBox(x,y,z,-5,-3,0,13,14,13,d);
    case PType::BridgeEnd:         return rotatedBox(x,y,z,-1,-3,0, 5,10,8,d);
    }
    return {};
}

// Java generatePiece + the static method_XXXXX factories: returns true
// and appends to f.children when a non-colliding piece was created.
bool tryCreate(Fortress& f, PType t, Random& rng, int x, int y, int z,
               FDir d, int depth) {
    FBox box = pieceBox(t, x, y, z, d);
    if (box.minY <= 10) return false;           // method_14809
    if (collides(f, box)) return false;         // method_14932
    Piece p;
    p.type = t; p.box = box; p.dir = d; p.depth = depth;
    switch (t) {
    case PType::CorridorLeftTurn:
    case PType::CorridorRightTurn:
        p.hasChest = rng.nextInt(3) == 0;
        break;
    case PType::BridgeEnd:
        p.endSeed = rng.nextInt();
        break;
    default: break;
    }
    f.children.push_back(p);
    return true;
}

// Java BridgeEnd.method_14797 — the terminator piece.
bool tryBridgeEnd(Fortress& f, Random& rng, int x, int y, int z,
                  FDir d, int depth) {
    return tryCreate(f, PType::BridgeEnd, rng, x, y, z, d, depth);
}

// Java method_14810: total weight of kinds that still have room; -1 when
// no capped kind has room (which forces BridgeEnd).
int pickKind(const PieceKind* kinds, int count, const int* used,
             bool& anyRoom) {
    bool room = false;
    int total = 0;
    for (int i = 0; i < count; ++i) {
        // Java removes a kind from its list once it hits maxCount.
        if (kinds[i].maxCount != 0 && used[i] >= kinds[i].maxCount) continue;
        if (kinds[i].maxCount > 0) room = true;
        total += kinds[i].weight;
    }
    anyRoom = room;
    return room ? total : -1;
}

// Java method_14811: weighted pick with up to 5 attempts.
// Returns children index of the new piece, or -1.
int spawnPiece(Fortress& f, const PieceKind* kinds, int kindCount,
               int* used, Random& rng, int x, int y, int z, FDir d,
               int childDepth) {
    bool anyRoom = false;
    const int m = pickKind(kinds, kindCount, used, anyRoom);
    const bool allowed = m > 0 && childDepth <= 30;
    if (!allowed) {
        if (tryBridgeEnd(f, rng, x, y, z, d, childDepth))
            return static_cast<int>(f.children.size()) - 1;
        return -1;
    }
    for (int attempt = 0; attempt < 5; ++attempt) {
        int o = rng.nextInt(m);
        int ki = -1;
        for (int i = 0; i < kindCount; ++i) {
            if (kinds[i].maxCount != 0 && used[i] >= kinds[i].maxCount)
                continue;  // removed from list
            o -= kinds[i].weight;
            if (o >= 0) continue;
            ki = i;
            break;
        }
        if (ki < 0) continue;
        const PieceKind& k = kinds[ki];
        // skip immediate repeat of the last kind unless allowed
        // (Java Start.field_14506 is shared across both kind lists)
        if (f.hasLastType && k.type == f.lastType && !k.allowRepeat)
            continue;
        const int before = static_cast<int>(f.children.size());
        if (!tryCreate(f, k.type, rng, x, y, z, d, childDepth)) continue;
        ++used[ki];
        f.lastType = k.type;
        f.hasLastType = true;
        return before;
    }
    if (tryBridgeEnd(f, rng, x, y, z, d, childDepth))
        return static_cast<int>(f.children.size()) - 1;
    return -1;
}

// Java method_14813.
void tryAdd(Fortress& f, const Piece& parent, bool corridor,
            int x, int y, int z, FDir d, Random& rng) {
    const FBox& sb = f.children[0].box;   // Start box
    if (std::abs(x - sb.minX) > 112 || std::abs(z - sb.minZ) > 112) {
        tryBridgeEnd(f, rng, x, y, z, d, parent.depth);
        return;
    }
    const PieceKind* kinds = corridor ? f.corridorKinds : f.bridgeKinds;
    const int kindCount = corridor ? 7 : 6;
    int* used = corridor ? f.corridorUsed : f.bridgeUsed;
    const int idx = spawnPiece(f, kinds, kindCount, used, rng, x, y, z, d,
                               parent.depth + 1);
    if (idx >= 0) f.pending.push_back(idx);
}

// Attach helpers — Java method_14814 (forward), 14812 (left), 14808 (right).
void attachFwd(Fortress& f, const Piece& p, int i, int j, bool corridor,
               Random& rng) {
    switch (p.dir) {
    case FDir::North:
        tryAdd(f, p, corridor, p.box.minX + i, p.box.minY + j, p.box.minZ - 1,
               FDir::North, rng);
        break;
    case FDir::South:
        tryAdd(f, p, corridor, p.box.minX + i, p.box.minY + j, p.box.maxZ + 1,
               FDir::South, rng);
        break;
    case FDir::West:
        tryAdd(f, p, corridor, p.box.minX - 1, p.box.minY + j, p.box.minZ + i,
               FDir::West, rng);
        break;
    case FDir::East:
        tryAdd(f, p, corridor, p.box.maxX + 1, p.box.minY + j, p.box.minZ + i,
               FDir::East, rng);
        break;
    }
}
void attachLeft(Fortress& f, const Piece& p, int i, int j, bool corridor,
                Random& rng) {
    switch (p.dir) {
    case FDir::North:
    case FDir::South:
        tryAdd(f, p, corridor, p.box.minX - 1, p.box.minY + i, p.box.minZ + j,
               FDir::West, rng);
        break;
    case FDir::West:
    case FDir::East:
        tryAdd(f, p, corridor, p.box.minX + j, p.box.minY + i, p.box.minZ - 1,
               FDir::North, rng);
        break;
    }
}
void attachRight(Fortress& f, const Piece& p, int i, int j, bool corridor,
                 Random& rng) {
    switch (p.dir) {
    case FDir::North:
    case FDir::South:
        tryAdd(f, p, corridor, p.box.maxX + 1, p.box.minY + i, p.box.minZ + j,
               FDir::East, rng);
        break;
    case FDir::West:
    case FDir::East:
        tryAdd(f, p, corridor, p.box.minX + j, p.box.minY + i, p.box.maxZ + 1,
               FDir::South, rng);
        break;
    }
}

// Java method_14918 per piece type.
void addChildren(Fortress& f, int idx, Random& rng) {
    const Piece p = f.children[idx];  // copy: children may grow
    switch (p.type) {
    case PType::Bridge:
        attachFwd(f, p, 1, 3, false, rng);
        break;
    case PType::BridgeCrossing:
        attachFwd(f, p, 8, 3, false, rng);
        attachLeft(f, p, 3, 8, false, rng);
        attachRight(f, p, 3, 8, false, rng);
        break;
    case PType::BridgeSmallCrossing:
        attachFwd(f, p, 2, 0, false, rng);
        attachLeft(f, p, 0, 2, false, rng);
        attachRight(f, p, 0, 2, false, rng);
        break;
    case PType::BridgeStairs:
        attachRight(f, p, 6, 2, false, rng);
        break;
    case PType::BridgePlatform:
    case PType::BridgeEnd:
        break;
    case PType::CorridorExit:
        attachFwd(f, p, 5, 3, true, rng);
        break;
    case PType::SmallCorridor:
        attachFwd(f, p, 1, 0, true, rng);
        break;
    case PType::CorridorLeftTurn:
        attachLeft(f, p, 0, 1, true, rng);
        break;
    case PType::CorridorRightTurn:
        attachRight(f, p, 0, 1, true, rng);
        break;
    case PType::CorridorCrossing:
        attachFwd(f, p, 1, 0, true, rng);
        attachLeft(f, p, 0, 1, true, rng);
        attachRight(f, p, 0, 1, true, rng);
        break;
    case PType::CorridorStairs:
        attachFwd(f, p, 1, 0, true, rng);
        break;
    case PType::CorridorBalcony: {
        const int i = (p.dir == FDir::West || p.dir == FDir::North) ? 5 : 1;
        attachLeft(f, p, 0, i, rng.nextInt(8) > 0, rng);
        attachRight(f, p, 0, i, rng.nextInt(8) > 0, rng);
        break;
    }
    case PType::CorridorNetherWartsRoom:
        attachFwd(f, p, 5, 3, true, rng);
        attachFwd(f, p, 5, 11, true, rng);
        break;
    }
}

// Java ChunkRandom.setStructureSeed(worldSeed, chunkX, chunkZ).
void setStructureSeed(Random& rng, std::int64_t worldSeed, int x, int z) {
    rng.setSeed(worldSeed);
    const std::int64_t l = rng.nextLong();
    const std::int64_t m = rng.nextLong();
    rng.setSeed((static_cast<std::int64_t>(x) * l) ^
                (static_cast<std::int64_t>(z) * m) ^ worldSeed);
}

// Build the full piece graph for one fortress start chunk.
Fortress buildFortress(std::int64_t worldSeed, int startChunkX,
                       int startChunkZ) {
    Fortress f;
    for (int i = 0; i < 6; ++i) f.bridgeKinds[i] = kBridgeKinds[i];
    for (int i = 0; i < 7; ++i) f.corridorKinds[i] = kCorridorKinds[i];

    Random rng;
    setStructureSeed(rng, worldSeed, startChunkX, startChunkZ);

    // Start: BridgeCrossing at (chunkX*16+2, 64, chunkZ*16+2), 19x10x19.
    const int sx = startChunkX * 16 + 2;
    const int sz = startChunkZ * 16 + 2;
    Piece start;
    start.type = PType::BridgeCrossing;
    start.box = {sx, 64, sz, sx + 18, 73, sz + 18};
    start.dir = static_cast<FDir>(rng.nextInt(4));  // HORIZONTAL.random
    start.depth = 0;
    f.children.push_back(start);
    f.pending.push_back(0);

    // Seed the Start's own attachments (BridgeCrossing.method_14918).
    addChildren(f, 0, rng);

    // Work queue: Java pops a random pending piece until empty.
    while (!f.pending.empty()) {
        const int pick = rng.nextInt(static_cast<int>(f.pending.size()));
        const int idx = f.pending[pick];
        f.pending.erase(f.pending.begin() + pick);  // Java list.remove(i)
        addChildren(f, idx, rng);
    }

    // method_14976: shift so union top lands in [48,70].
    FBox u = f.children[0].box;
    for (size_t i = 1; i < f.children.size(); ++i) {
        const FBox& b = f.children[i].box;
        u.minX = std::min(u.minX, b.minX); u.minY = std::min(u.minY, b.minY);
        u.minZ = std::min(u.minZ, b.minZ); u.maxX = std::max(u.maxX, b.maxX);
        u.maxY = std::max(u.maxY, b.maxY); u.maxZ = std::max(u.maxZ, b.maxZ);
    }
    const int k = 70 - 48 + 1 - (u.maxY - u.minY + 1);
    const int l = k > 1 ? 48 + rng.nextInt(k) : 48;
    const int dy = l - u.minY;
    if (dy != 0)
        for (Piece& p : f.children) {
            p.box.minY += dy; p.box.maxY += dy;
        }
    return f;
}

} // namespace

// Java NetherFortressFeature.shouldStartAt placement.
bool NetherFortressGenerator::isFortressStartChunk(std::int64_t seed,
                                                   int chunkX, int chunkZ) {
    const int i = chunkX >> 4;
    const int j = chunkZ >> 4;
    Random rng;
    rng.setSeed(static_cast<std::int64_t>(static_cast<std::int32_t>(i ^ (j << 4))) ^ seed);
    rng.nextInt();
    if (rng.nextInt(3) != 0) return false;
    if (chunkX != (i << 4) + 4 + rng.nextInt(8)) return false;
    if (chunkZ != (j << 4) + 4 + rng.nextInt(8)) return false;
    return true;
}

// For a given chunk, return the fortress start chunk in its region if
// this chunk is not it (used by /locate scans).
std::pair<int, int> NetherFortressGenerator::fortressStartForRegion(
        std::int64_t seed, int chunkX, int chunkZ) {
    const int i = chunkX >> 4;
    const int j = chunkZ >> 4;
    Random rng;
    rng.setSeed(static_cast<std::int64_t>(static_cast<std::int32_t>(i ^ (j << 4))) ^ seed);
    rng.nextInt();
    if (rng.nextInt(3) != 0)
        return {std::numeric_limits<int>::min(), std::numeric_limits<int>::min()};
    const int sx = (i << 4) + 4 + rng.nextInt(8);
    const int sz = (j << 4) + 4 + rng.nextInt(8);
    return {sx, sz};
}

void NetherFortressGenerator::generate(StructureContext& context) {
    Vol vol{context};
    const FB fb = makeBlocks();

    // Chunk coords covered by this volume.
    const int chunkX0 = context.originX / 16;
    const int chunkZ0 = context.originZ / 16;
    const int chunkX1 = (context.originX + context.width - 1) / 16;
    const int chunkZ1 = (context.originZ + context.depth - 1) / 16;

    // Fortress pieces reach ~130 blocks from the start chunk; scan a
    // generous window of 16-chunk regions around this chunk.
    constexpr int kScanChunks = 10;
    const int rx0 = (chunkX0 - kScanChunks) >> 4;
    const int rx1 = (chunkX1 + kScanChunks) >> 4;
    const int rz0 = (chunkZ0 - kScanChunks) >> 4;
    const int rz1 = (chunkZ1 + kScanChunks) >> 4;

    for (int rx = rx0; rx <= rx1; ++rx) {
        for (int rz = rz0; rz <= rz1; ++rz) {
            // Reproduce shouldStartAt for the region's candidate chunk.
            Random rng;
            rng.setSeed(static_cast<std::int64_t>(
                            static_cast<std::int32_t>(rx ^ (rz << 4))) ^
                        context.worldSeed);
            rng.nextInt();
            if (rng.nextInt(3) != 0) continue;
            const int scx = (rx << 4) + 4 + rng.nextInt(8);
            const int scz = (rz << 4) + 4 + rng.nextInt(8);
            // Only generate when the start chunk is near this chunk.
            if (scx < chunkX0 - kScanChunks || scx > chunkX1 + kScanChunks ||
                scz < chunkZ0 - kScanChunks || scz > chunkZ1 + kScanChunks)
                continue;

            Fortress f = buildFortress(context.worldSeed, scx, scz);
            const int wx0 = context.originX, wz0 = context.originZ;
            const int wx1 = context.originX + context.width - 1;
            const int wz1 = context.originZ + context.depth - 1;
            for (const Piece& p : f.children) {
                // Java method_16654: XZ intersect with the chunk, margin 0.
                if (p.box.maxX < wx0 || p.box.minX > wx1 ||
                    p.box.maxZ < wz0 || p.box.minZ > wz1)
                    continue;
                genPiece(vol, p, fb);
            }
        }
    }
}

} // namespace world::structure
