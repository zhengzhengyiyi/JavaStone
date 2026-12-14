// Faithful port of Java's StrongholdGenerator (1.15): a Start
// SpiralStaircase at a ring-placement start chunk grows a weighted
// piece graph (corridors, prison halls, turns, square rooms, stairs,
// five-way crossings, chest corridors, library, portal room) using the
// same attach rules, depth/weight caps, and 112-block limit, then the
// union is shifted so its top lands in Java's method_14978 band and
// re-rolled until a PortalRoom was placed.
//
// Placement: StrongholdFeature.initialize() concentric rings
// (distance 32, count 128, spread 3) — see startChunks() below.

#include "world/structure/StrongholdGenerator.h"
#include "world/structure/StructureContext.h"
#include "world/ChestLoot.h"
#include "world/structure/StructureFeature.h"
#include "world/gen/ChunkRandom.h"
#include "block/Blocks.h"
#include "util/Random.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <limits>
#include <mutex>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

namespace world::structure {
namespace {

using block::BlockId;

constexpr double kTwoPi = 6.28318530717958647692;

// Java Direction.Type.HORIZONTAL order: [north, east, south, west].
enum class SDir : int { North = 0, East = 1, South = 2, West = 3 };

struct SBox {
    int minX, minY, minZ, maxX, maxY, maxZ;
    bool intersects(const SBox& o) const {
        return maxX >= o.minX && minX <= o.maxX && maxZ >= o.minZ &&
               minZ <= o.maxZ && maxY >= o.minY && minY <= o.maxY;
    }
};

// Java BlockBox.rotated.
SBox rotatedBox(int x, int y, int z, int ox, int oy, int oz,
                int sx, int sy, int sz, SDir d) {
    switch (d) {
    case SDir::North:
        return {x + ox, y + oy, z - sz + 1 + oz,
                x + sx - 1 + ox, y + sy - 1 + oy, z + oz};
    case SDir::West:
        return {x - sz + 1 + oz, y + oy, z + ox,
                x + oz, y + sy - 1 + oy, z + sx - 1 + ox};
    case SDir::East:
        return {x + oz, y + oy, z + ox,
                x + sz - 1 + oz, y + sy - 1 + oy, z + sx - 1 + ox};
    case SDir::South:
    default:
        return {x + ox, y + oy, z + oz,
                x + sx - 1 + ox, y + sy - 1 + oy, z + sz - 1 + oz};
    }
}

enum class SKind : std::uint8_t {
    Corridor, PrisonHall, LeftTurn, RightTurn, SquareRoom, Stairs,
    SpiralStair, FiveWay, ChestCorridor, Library, PortalRoom, SmallCorridor,
    Start
};

enum class Entrance : std::uint8_t { Opening, WoodDoor, Grates, IronDoor };

struct SPiece {
    SKind kind = SKind::Corridor;
    SBox box{0, 0, 0, 0, 0, 0};
    SDir dir = SDir::North;
    int depth = 0;
    Entrance entrance = Entrance::Opening;
    // kind-specific ctor fields
    int roomType = 0;                 // SquareRoom
    bool tall = false;                // Library
    bool leftExit = false, rightExit = false;          // Corridor
    bool lowerLeft = false, upperLeft = false,
         lowerRight = false, upperRight = false;       // FiveWay
    int smallLen = 0;                 // SmallCorridor
    bool isStartPiece = false;        // SpiralStaircase "Source"
};

// Java field_15265 weighted table (order matters for the pick walk).
struct KindDef {
    SKind kind;
    int weight;
    int maxCount;   // 0 = unlimited
    int minDepth;   // Java method_14862 override: Library >4, PortalRoom >5
};
const KindDef kKinds[] = {
    {SKind::Corridor,        40, 0, 0},
    {SKind::PrisonHall,       5, 5, 0},
    {SKind::LeftTurn,        20, 0, 0},
    {SKind::RightTurn,       20, 0, 0},
    {SKind::SquareRoom,      10, 6, 0},
    {SKind::Stairs,           5, 5, 0},
    {SKind::SpiralStair,      5, 5, 0},
    {SKind::FiveWay,          5, 4, 0},
    {SKind::ChestCorridor,    5, 4, 0},
    {SKind::Library,         10, 2, 5},   // usable when depth > 4
    {SKind::PortalRoom,      20, 1, 6},   // usable when depth > 5
};
constexpr int kKindCount = sizeof(kKinds) / sizeof(kKinds[0]);

struct Vol {
    StructureContext& c;
    // Java passes each chunk's BlockBox(minX,minZ,maxX,maxZ) (full height)
    // into piece.generate(); addBlock/getBlockAt clip to it. For 16x16
    // contexts this equals the whole volume; for larger snapshot regions
    // generate() narrows it to the chunk currently being stamped.
    int clipX0 = 0, clipX1 = 0, clipZ0 = 0, clipZ1 = 0;
    void set(int wx, int wy, int wz, std::uint16_t id) {
        const int lx = wx - c.originX, lz = wz - c.originZ;
        if (lx < 0 || lx >= c.width || lz < 0 || lz >= c.depth) return;
        if (wy < c.minY || wy >= c.minY + c.height) return;
        if (wx < clipX0 || wx > clipX1 || wz < clipZ0 || wz > clipZ1) return;
        c.blocks[(static_cast<std::size_t>(wy - c.minY) * c.depth + lz) *
                     c.width + lx] = id;
    }
    std::uint16_t get(int wx, int wy, int wz) const {
        const int lx = wx - c.originX, lz = wz - c.originZ;
        if (lx < 0 || lx >= c.width || lz < 0 || lz >= c.depth) return 0;
        if (wy < c.minY || wy >= c.minY + c.height) return 0;
        if (wx < clipX0 || wx > clipX1 || wz < clipZ0 || wz > clipZ1) return 0;
        return c.blocks[(static_cast<std::size_t>(wy - c.minY) * c.depth +
                         lz) * c.width + lx];
    }
    bool inChunk(int wx, int wy, int wz) const {
        const int lx = wx - c.originX, lz = wz - c.originZ;
        return lx >= 0 && lx < c.width && lz >= 0 && lz < c.depth &&
               wy >= c.minY && wy < c.minY + c.height &&
               wx >= clipX0 && wx <= clipX1 && wz >= clipZ0 && wz <= clipZ1;
    }
};

// Cached block-state ids resolved once per stamping pass.
struct SB {
    std::uint16_t air = 0, caveAir = 0;
    std::uint16_t stoneBricks = 0, mossyBricks = 0, crackedBricks = 0,
                  chiseledBricks = 0, infestedBricks = 0;
    std::uint16_t cobble = 0, cobbleStairs = 0, brickStairs = 0;
    std::uint16_t brickSlab = 0, smoothSlab = 0;
    std::uint16_t planks = 0, bookshelf = 0, cobweb = 0;
    std::uint16_t water = 0, lava = 0, chest = 0, spawner = 0,
                  silverfishSpawner = 0;
    std::uint16_t torch = 0, wallTorch[4] = {}, ladder[4] = {};
    std::uint16_t buttonWall[2] = {};
    std::uint16_t ironDoor[2] = {}, ironDoorW[2] = {}, oakDoor[2] = {};
    std::uint16_t endPortal = 0;
    std::uint16_t bars[16] = {};    // n|e|s|w bits 0..3
    std::uint16_t fence[16] = {};
    std::uint16_t stairs[4] = {};   // facing n/e/s/w, bottom, straight
    std::uint16_t frame[8] = {};    // facing*2+eye -> see frameId()
};

SB& blocks() {
    static SB b = [] {
        SB s;
        auto sid = [](const std::string& n) {
            return static_cast<std::uint16_t>(block::Blocks::getId(n));
        };
        auto st = [](const std::string& n,
                     std::unordered_map<std::string, std::string> p) {
            return static_cast<std::uint16_t>(block::Blocks::stateId(n, p));
        };
        s.air = sid("minecraft:air");
        s.caveAir = sid("minecraft:cave_air");
        s.stoneBricks = sid("minecraft:stone_bricks");
        s.mossyBricks = sid("minecraft:mossy_stone_bricks");
        s.crackedBricks = sid("minecraft:cracked_stone_bricks");
        s.chiseledBricks = sid("minecraft:chiseled_stone_bricks");
        s.infestedBricks = sid("minecraft:infested_stone_bricks");
        s.cobble = sid("minecraft:cobblestone");
        s.planks = sid("minecraft:oak_planks");
        s.bookshelf = sid("minecraft:bookshelf");
        s.cobweb = sid("minecraft:cobweb");
        s.water = sid("minecraft:water");
        s.lava = sid("minecraft:lava");
        s.chest = sid("minecraft:chest");
        s.spawner = sid("minecraft:spawner");
        s.silverfishSpawner = static_cast<std::uint16_t>(block::Blocks::stateId(
            "minecraft:spawner", {{"mob", "silverfish"}}));
        s.torch = sid("minecraft:torch");
        s.endPortal = sid("minecraft:end_portal");

        const char* kDir[] = {"north", "east", "south", "west"};
        for (int i = 0; i < 4; ++i) {
            s.wallTorch[i] = st("minecraft:wall_torch", {{"facing", kDir[i]}});
            s.ladder[i] = st("minecraft:ladder", {{"facing", kDir[i]}});
            s.stairs[i] = st("minecraft:cobblestone_stairs",
                {{"facing", kDir[i]}, {"half", "bottom"}, {"shape", "straight"}});
        }
        // Java places STONE_BUTTON with FACING north/south; FACE stays at
        // its default (wall — AbstractButtonBlock default state).
        s.buttonWall[0] = st("minecraft:stone_button",
            {{"face", "wall"}, {"facing", "north"}, {"powered", "false"}});
        s.buttonWall[1] = st("minecraft:stone_button",
            {{"face", "wall"}, {"facing", "south"}, {"powered", "false"}});
        // Java oak/iron doors use default facing=north; halves lower/upper.
        s.oakDoor[0] = st("minecraft:oak_door",
            {{"facing", "north"}, {"half", "lower"}, {"hinge", "left"}, {"open", "false"}});
        s.oakDoor[1] = st("minecraft:oak_door",
            {{"facing", "north"}, {"half", "upper"}, {"hinge", "left"}, {"open", "false"}});
        s.ironDoor[0] = st("minecraft:iron_door",
            {{"facing", "north"}, {"half", "lower"}, {"hinge", "left"}, {"open", "false"}});
        s.ironDoor[1] = st("minecraft:iron_door",
            {{"facing", "north"}, {"half", "upper"}, {"hinge", "left"}, {"open", "false"}});
        // PrisonHall doors face WEST in Java.
        s.ironDoorW[0] = st("minecraft:iron_door",
            {{"facing", "west"}, {"half", "lower"}, {"hinge", "left"}, {"open", "false"}});
        s.ironDoorW[1] = st("minecraft:iron_door",
            {{"facing", "west"}, {"half", "upper"}, {"hinge", "left"}, {"open", "false"}});
        s.cobbleStairs = st("minecraft:cobblestone_stairs",
            {{"facing", "south"}, {"half", "bottom"}, {"shape", "straight"}});
        s.brickStairs = st("minecraft:stone_brick_stairs",
            {{"facing", "north"}, {"half", "bottom"}, {"shape", "straight"}});
        s.brickSlab = st("minecraft:stone_brick_slab", {{"type", "bottom"}});
        s.smoothSlab = st("minecraft:smooth_stone_slab", {{"type", "bottom"}});
        // iron bars: n/e/s/w connection props
        for (int m = 0; m < 16; ++m) {
            s.bars[m] = st("minecraft:iron_bars", {
                {"north", (m & 1) ? "true" : "false"},
                {"east",  (m & 2) ? "true" : "false"},
                {"south", (m & 4) ? "true" : "false"},
                {"west",  (m & 8) ? "true" : "false"}});
            s.fence[m] = st("minecraft:oak_fence", {
                {"north", (m & 1) ? "true" : "false"},
                {"east",  (m & 2) ? "true" : "false"},
                {"south", (m & 4) ? "true" : "false"},
                {"west",  (m & 8) ? "true" : "false"}});
        }
        // end portal frames: facing index follows SDir order {N,E,S,W}
        const char* kFace[] = {"north", "east", "south", "west"};
        for (int f = 0; f < 4; ++f)
            for (int e = 0; e < 2; ++e)
                s.frame[f * 2 + e] = st("minecraft:end_portal_frame",
                    {{"eye", e ? "true" : "false"}, {"facing", kFace[f]}});
        return s;
    }();
    return b;
}

bool isAirId(std::uint16_t id) {
    const SB& b = blocks();
    return id == b.air || id == b.caveAir;
}

// smooth stone slab DOUBLE variant (FiveWay crossing centre).
std::uint16_t slabDoubleId() {
    static const std::uint16_t id = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:smooth_stone_slab",
                               {{"type", "double"}}));
    return id;
}

// ---- StructurePiece transforms -------------------------------------

int applyX(const SPiece& p, int x, int z) {
    switch (p.dir) {
    case SDir::North:
    case SDir::South: return p.box.minX + x;
    case SDir::West:  return p.box.maxX - z;
    case SDir::East:  return p.box.minX + z;
    }
    return x;
}
int applyY(const SPiece& p, int y) { return p.box.minY + y; }
int applyZ(const SPiece& p, int x, int z) {
    switch (p.dir) {
    case SDir::North: return p.box.maxZ - z;
    case SDir::South: return p.box.minZ + z;
    case SDir::West:
    case SDir::East:  return p.box.minZ + x;
    }
    return z;
}

// ---- Piece generation context --------------------------------------

// Java StructurePiece.addBlock applies mirror(LEFT_RIGHT for South/West
// pieces) then rotate(CW90 for West/East pieces) to directional block
// states. Facing flips only for Z-axis directions (N<->S) under mirror;
// CW90 maps N->E->S->W. DoorBlock.mirror additionally cycles HINGE for any
// mirrored piece. Non-directional states pass through unchanged.
std::uint16_t xformState(std::uint16_t id, SDir dir) {
    if (dir == SDir::North) return id;
    static thread_local std::unordered_map<std::uint64_t, std::uint16_t> cache;
    const std::uint64_t key = (static_cast<std::uint64_t>(static_cast<int>(dir)) << 16) | id;
    if (const auto it = cache.find(key); it != cache.end()) return it->second;

    const auto& def = block::Blocks::fromRawId(id);
    const std::string stateKey = block::Blocks::stateKeyOf(
        static_cast<block::BlockId>(id));
    std::uint16_t out = id;
    if (!stateKey.empty()) {
        std::unordered_map<std::string, std::string> props;
        std::size_t pos = 0;
        while (pos < stateKey.size()) {
            const auto semi = stateKey.find(';', pos);
            const auto eq = stateKey.find('=', pos);
            if (eq == std::string::npos) break;
            props.emplace(stateKey.substr(pos, eq - pos),
                          stateKey.substr(eq + 1,
                              semi == std::string::npos
                                  ? std::string::npos : semi - eq - 1));
            if (semi == std::string::npos) break;
            pos = semi + 1;
        }
        static const char* kDir[] = {"north", "east", "south", "west"};
        auto facingIdx = [](const std::string& d) {
            for (int i = 0; i < 4; ++i)
                if (d == kDir[i]) return i;
            return -1;
        };
        const bool mirrored = dir == SDir::South || dir == SDir::West;
        const bool rotated = dir == SDir::West || dir == SDir::East;
        if (const auto it = props.find("facing"); it != props.end()) {
            int fi = facingIdx(it->second);
            if (fi >= 0) {
                // Mirror LEFT_RIGHT: flip Z-axis facings (N<->S).
                if (mirrored && (fi == 0 || fi == 2)) fi = 2 - fi;
                // Rotate CW90: N->E->S->W.
                if (rotated) fi = (fi + 1) & 3;
                it->second = kDir[fi];
            }
        }
        if (mirrored) {
            if (const auto it = props.find("hinge"); it != props.end())
                it->second = it->second == "left" ? "right" : "left";
        }
        out = static_cast<std::uint16_t>(
            block::Blocks::stateId(def.name, props));
    }
    cache.emplace(key, out);
    return out;
}

struct Gen {
    Vol& v;
    Random& rng;
    const SB& b = blocks();

    void add(int x, int y, int z, std::uint16_t id, const SPiece& p) {
        v.set(applyX(p, x, z), applyY(p, y), applyZ(p, x, z),
              xformState(id, p.dir));
    }
    // getBlockAt: AIR outside the piece clip is handled by Vol::get.
    bool isAirAt(int x, int y, int z, const SPiece& p) const {
        return isAirId(v.get(applyX(p, x, z), applyY(p, y), applyZ(p, x, z)));
    }
    // Java fillWithOutline(randomizer): shell gets stone-brick mix,
    // interior CAVE_AIR; replaceBlocks=true preserves existing air.
    void fillOutline(const SPiece& p, int x0, int y0, int z0,
                     int x1, int y1, int z1, bool keepAir) {
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                for (int z = z0; z <= z1; ++z) {
                    if (keepAir && isAirAt(x, y, z, p)) continue;
                    const bool shell = (y == y0 || y == y1 || x == x0 ||
                                        x == x1 || z == z0 || z == z1);
                    std::uint16_t id;
                    if (!shell) {
                        id = b.caveAir;
                    } else {
                        const float f = rng.nextFloat();
                        id = f < 0.2f ? b.crackedBricks
                             : f < 0.5f ? b.mossyBricks
                             : f < 0.55f ? b.infestedBricks
                                        : b.stoneBricks;
                    }
                    add(x, y, z, id, p);
                }
    }
    // Java fillWithOutline(state, inside, bl).
    void fillOutline(const SPiece& p, int x0, int y0, int z0,
                     int x1, int y1, int z1,
                     std::uint16_t shell, std::uint16_t inside, bool keepAir) {
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                for (int z = z0; z <= z1; ++z) {
                    if (keepAir && isAirAt(x, y, z, p)) continue;
                    const bool edge = (y == y0 || y == y1 || x == x0 ||
                                       x == x1 || z == z0 || z == z1);
                    add(x, y, z, edge ? shell : inside, p);
                }
    }
    // Java fillWithOutlineUnderSealevel(0.07, cobweb, cobweb, false,false).
    void cobwebs(const SPiece& p, int x0, int y0, int z0,
                 int x1, int y1, int z1) {
        for (int y = y0; y <= y1; ++y)
            for (int x = x0; x <= x1; ++x)
                for (int z = z0; z <= z1; ++z)
                    if (rng.nextFloat() <= 0.07f)
                        add(x, y, z, b.cobweb, p);
    }
    void threshold(const SPiece& p, float t, int x, int y, int z,
                   std::uint16_t id) {
        if (rng.nextFloat() < t) add(x, y, z, id, p);
    }
    void chest(const SPiece& p, int x, int y, int z) {
        const int wx = applyX(p, x, z), wy = applyY(p, y), wz = applyZ(p, x, z);
        if (!v.inChunk(wx, wy, wz)) return;
        if (v.get(wx, wy, wz) == b.chest) return;
        v.set(wx, wy, wz, b.chest);
        // Java loot tables: corridor / crossing / library per piece kind.
        const char* table = "chests/stronghold_crossing";
        if (p.kind == SKind::ChestCorridor)
            table = "chests/stronghold_corridor";
        else if (p.kind == SKind::Library)
            table = "chests/stronghold_library";
        ChestLoot::record(v.c.dimension, wx, wy, wz, table, v.c.worldSeed);
    }
    void entrance(const SPiece& p, Entrance type, int x, int y, int z) {
        switch (type) {
        case Entrance::Opening:
            fillOutline(p, x, y, z, x + 2, y + 2, z, b.air, b.air, false);
            break;
        case Entrance::WoodDoor:
            add(x, y, z, b.stoneBricks, p);
            add(x, y + 1, z, b.stoneBricks, p);
            add(x, y + 2, z, b.stoneBricks, p);
            add(x + 1, y + 2, z, b.stoneBricks, p);
            add(x + 2, y + 2, z, b.stoneBricks, p);
            add(x + 2, y + 1, z, b.stoneBricks, p);
            add(x + 2, y, z, b.stoneBricks, p);
            add(x + 1, y, z, b.oakDoor[0], p);
            add(x + 1, y + 1, z, b.oakDoor[1], p);
            break;
        case Entrance::Grates:
            // Java: CAVE_AIR at (x+1,y),(x+1,y+1); bars {W},{W},{E,W}x3,{E},{E}
            add(x + 1, y, z, b.caveAir, p);
            add(x + 1, y + 1, z, b.caveAir, p);
            add(x, y, z, b.bars[8], p);        // {west}
            add(x, y + 1, z, b.bars[8], p);    // {west}
            add(x, y + 2, z, b.bars[2 | 8], p);// {east,west}
            add(x + 1, y + 2, z, b.bars[2 | 8], p);
            add(x + 2, y + 2, z, b.bars[2 | 8], p);
            add(x + 2, y + 1, z, b.bars[2], p);// {east}
            add(x + 2, y, z, b.bars[2], p);    // {east}
            break;
        case Entrance::IronDoor:
            add(x, y, z, b.stoneBricks, p);
            add(x, y + 1, z, b.stoneBricks, p);
            add(x, y + 2, z, b.stoneBricks, p);
            add(x + 1, y + 2, z, b.stoneBricks, p);
            add(x + 2, y + 2, z, b.stoneBricks, p);
            add(x + 2, y + 1, z, b.stoneBricks, p);
            add(x + 2, y, z, b.stoneBricks, p);
            add(x + 1, y, z, b.ironDoor[0], p);
            add(x + 1, y + 1, z, b.ironDoor[1], p);
            add(x + 2, y + 1, z + 1, b.buttonWall[0], p);
            add(x + 2, y + 1, z - 1, b.buttonWall[1], p);
            break;
        }
    }
};

// ---- Graph construction --------------------------------------------

struct Graph {
    std::vector<SPiece> pieces;   // children, Start at [0]
    std::vector<int> pending;     // field_15282 indices
    int used[kKindCount] = {};
    int lastKind = -1;            // field_15284 (kind index)
    int forcedKind = -1;          // field_15266
    int portalIdx = -1;           // field_15283
    int totalWeight = 0;          // field_15264
    bool anyCappedLeft = false;   // method_14852 result
};

int kindIndex(SKind k) {
    for (int i = 0; i < kKindCount; ++i)
        if (kKinds[i].kind == k) return i;
    return -1;
}

// method_14852: recompute total weight; true while a capped kind has
// remaining uses (unlimited kinds alone cannot sustain growth).
void refreshKinds(Graph& g) {
    g.totalWeight = 0;
    g.anyCappedLeft = false;
    for (int i = 0; i < kKindCount; ++i) {
        const KindDef& d = kKinds[i];
        const bool active = d.maxCount == 0 || g.used[i] < d.maxCount;
        if (active) g.totalWeight += d.weight;
        // Kinds are removed from the Java list once maxed; capped kinds
        // still under their cap keep generation alive.
        if (d.maxCount > 0 && g.used[i] < d.maxCount) g.anyCappedLeft = true;
    }
}

bool depthOk(const KindDef& d, int depth) {
    // Java: base method_14862 = (max==0 || used<max); Library/PortalRoom
    // add depth gates (depth > 4 / > 5). Cap check happens via active.
    return depth >= d.minDepth;
}

// method_14932: first piece whose box intersects.
int intersecting(const Graph& g, const SBox& box) {
    for (std::size_t i = 0; i < g.pieces.size(); ++i)
        if (g.pieces[i].box.intersects(box)) return static_cast<int>(i);
    return -1;
}

// method_14871: piece boxes must start above y=10.
bool boxOk(const SBox& b) { return b.minY > 10; }

// SmallCorridor.method_14857: find a short corridor box beside an
// intersecting piece at the same level.
bool smallCorridorBox(const Graph& g, int x, int y, int z, SDir d,
                      SBox& out) {
    SBox box = rotatedBox(x, y, z, -1, -1, 0, 5, 5, 4, d);
    const int hit = intersecting(g, box);
    if (hit < 0) return false;
    const SBox& other = g.pieces[hit].box;
    if (other.minY == box.minY) {
        for (int m = 3; m >= 1; --m) {
            const SBox probe = rotatedBox(x, y, z, -1, -1, 0, 5, 5, m - 1, d);
            if (other.intersects(probe)) continue;
            out = rotatedBox(x, y, z, -1, -1, 0, 5, 5, m, d);
            return true;
        }
    }
    return false;
}

// Per-kind factories (method_14847 dispatch). Java validates the
// candidate box BEFORE constructing the piece, so rng is only consumed
// (entry door, room type, exits) once the box is known valid.
bool makePiece(Graph& g, SKind kind, Random& rng, int x, int y, int z,
               SDir d, int depth, SPiece& out) {
    auto door = [&](SPiece& p) {
        switch (rng.nextInt(5)) {
        case 2: p.entrance = Entrance::WoodDoor; break;
        case 3: p.entrance = Entrance::Grates; break;
        case 4: p.entrance = Entrance::IronDoor; break;
        default: p.entrance = Entrance::Opening; break;
        }
    };
    auto valid = [&](const SBox& box) {
        return boxOk(box) && intersecting(g, box) < 0;
    };
    SPiece p;
    p.kind = kind;
    p.dir = d;
    p.depth = depth;
    switch (kind) {
    case SKind::Corridor:
        p.box = rotatedBox(x, y, z, -1, -1, 0, 5, 5, 7, d);
        if (!valid(p.box)) return false;
        door(p);
        p.leftExit = rng.nextInt(2) == 0;
        p.rightExit = rng.nextInt(2) == 0;
        break;
    case SKind::PrisonHall:
        p.box = rotatedBox(x, y, z, -1, -1, 0, 9, 5, 11, d);
        if (!valid(p.box)) return false;
        door(p);
        break;
    case SKind::LeftTurn:
        p.box = rotatedBox(x, y, z, -1, -1, 0, 5, 5, 5, d);
        if (!valid(p.box)) return false;
        door(p);
        break;
    case SKind::RightTurn:
        p.box = rotatedBox(x, y, z, -1, -1, 0, 5, 5, 5, d);
        if (!valid(p.box)) return false;
        door(p);
        break;
    case SKind::SquareRoom:
        p.box = rotatedBox(x, y, z, -4, -1, 0, 11, 7, 11, d);
        if (!valid(p.box)) return false;
        door(p);
        p.roomType = rng.nextInt(5);
        break;
    case SKind::Stairs:
        p.box = rotatedBox(x, y, z, -1, -7, 0, 5, 11, 8, d);
        if (!valid(p.box)) return false;
        door(p);
        break;
    case SKind::SpiralStair:
        p.box = rotatedBox(x, y, z, -1, -7, 0, 5, 11, 5, d);
        if (!valid(p.box)) return false;
        door(p);
        break;
    case SKind::FiveWay:
        p.box = rotatedBox(x, y, z, -4, -3, 0, 10, 9, 11, d);
        if (!valid(p.box)) return false;
        door(p);
        p.lowerLeft = rng.nextBoolean();
        p.upperLeft = rng.nextBoolean();
        p.lowerRight = rng.nextBoolean();
        p.upperRight = rng.nextInt(3) > 0;
        break;
    case SKind::ChestCorridor:
        p.box = rotatedBox(x, y, z, -1, -1, 0, 5, 5, 7, d);
        if (!valid(p.box)) return false;
        door(p);
        break;
    case SKind::Library: {
        // Java tries tall first, then short; ctor only runs if clear.
        SBox tall = rotatedBox(x, y, z, -4, -1, 0, 14, 11, 15, d);
        SBox short_ = rotatedBox(x, y, z, -4, -1, 0, 14, 6, 15, d);
        if (valid(tall)) {
            p.box = tall;
        } else if (valid(short_)) {
            p.box = short_;
        } else {
            return false;
        }
        door(p);
        p.tall = p.box.maxY - p.box.minY + 1 > 6;
        break;
    }
    case SKind::PortalRoom:
        p.box = rotatedBox(x, y, z, -4, -1, 0, 11, 8, 16, d);
        if (!valid(p.box)) return false;
        break;
    default:
        return false;
    }
    out = p;
    return true;
}

// method_14851: weighted pick with 5 attempts, then SmallCorridor.
// Returns piece index into g.pieces or -1.
int pickPiece(Graph& g, Random& rng, int x, int y, int z, SDir d,
              int depth, const SBox& startBox) {
    refreshKinds(g);
    if (!g.anyCappedLeft) return -1;

    // countUsage=false replicates Java's forced field_15266 path, which
    // bypasses method_14862/field_15284 bookkeeping entirely.
    auto tryKind = [&](int ki, bool countUsage) -> int {
        SPiece p;
        if (!makePiece(g, kKinds[ki].kind, rng, x, y, z, d, depth, p))
            return -1;
        if (countUsage) ++g.used[ki];
        g.pieces.push_back(p);
        g.pending.push_back(static_cast<int>(g.pieces.size()) - 1);
        if (kKinds[ki].kind == SKind::PortalRoom) g.portalIdx = g.pending.back();
        return static_cast<int>(g.pieces.size()) - 1;
    };

    if (g.forcedKind >= 0) {
        const int ki = g.forcedKind;
        g.forcedKind = -1;
        const int r = tryKind(ki, false);
        if (r >= 0) return r;
    }

    for (int attempt = 0; attempt < 5; ++attempt) {
        if (g.totalWeight <= 0) break;
        int n = rng.nextInt(g.totalWeight);
        for (int ki = 0; ki < kKindCount; ++ki) {
            const KindDef& def = kKinds[ki];
            const bool active = def.maxCount == 0 || g.used[ki] < def.maxCount;
            if (!active) continue;
            n -= def.weight;
            if (n >= 0) continue;
            if (!depthOk(def, depth) || ki == g.lastKind) goto nextAttempt;
            {
                const int r = tryKind(ki, true);
                if (r < 0) continue;   // Java: continue -> next kind (n fails)
                g.lastKind = ki;      // field_15284 — weighted path only
                return r;
            }
        }
    nextAttempt:;
    }

    // Fallback: SmallCorridor beside an intersecting piece.
    SBox box;
    if (smallCorridorBox(g, x, y, z, d, box) && box.minY > 1) {
        SPiece p;
        p.kind = SKind::SmallCorridor;
        p.box = box;
        p.dir = d;
        p.depth = depth;
        p.smallLen = (d == SDir::North || d == SDir::South)
                         ? box.maxZ - box.minZ + 1
                         : box.maxX - box.minX + 1;
        g.pieces.push_back(p);
        g.pending.push_back(static_cast<int>(g.pieces.size()) - 1);
        return static_cast<int>(g.pieces.size()) - 1;
    }
    (void)startBox;
    return -1;
}

// method_14854: depth/112-block gates then pick.
void tryAdd(Graph& g, Random& rng, int x, int y, int z, SDir d,
            int depth, const SBox& startBox) {
    if (depth > 50) return;
    if (std::abs(x - startBox.minX) > 112 || std::abs(z - startBox.minZ) > 112)
        return;
    pickPiece(g, rng, x, y, z, d, depth + 1, startBox);
}

// Attachment helpers (Piece.method_14874/14870/14873).
void attachFront(Graph& g, Random& rng, const SPiece& p, int i, int j,
                 const SBox& startBox) {
    const SBox& b = p.box;
    switch (p.dir) {
    case SDir::North:
        tryAdd(g, rng, b.minX + i, b.minY + j, b.minZ - 1, SDir::North,
               p.depth, startBox);
        break;
    case SDir::South:
        tryAdd(g, rng, b.minX + i, b.minY + j, b.maxZ + 1, SDir::South,
               p.depth, startBox);
        break;
    case SDir::West:
        tryAdd(g, rng, b.minX - 1, b.minY + j, b.minZ + i, SDir::West,
               p.depth, startBox);
        break;
    case SDir::East:
        tryAdd(g, rng, b.maxX + 1, b.minY + j, b.minZ + i, SDir::East,
               p.depth, startBox);
        break;
    }
}
void attachLeft(Graph& g, Random& rng, const SPiece& p, int i, int j,
                const SBox& startBox) {
    const SBox& b = p.box;
    switch (p.dir) {
    case SDir::North:
    case SDir::South:
        tryAdd(g, rng, b.minX - 1, b.minY + i, b.minZ + j, SDir::West,
               p.depth, startBox);
        break;
    case SDir::West:
    case SDir::East:
        tryAdd(g, rng, b.minX + j, b.minY + i, b.minZ - 1, SDir::North,
               p.depth, startBox);
        break;
    }
}
void attachRight(Graph& g, Random& rng, const SPiece& p, int i, int j,
                 const SBox& startBox) {
    const SBox& b = p.box;
    switch (p.dir) {
    case SDir::North:
    case SDir::South:
        tryAdd(g, rng, b.maxX + 1, b.minY + i, b.minZ + j, SDir::East,
               p.depth, startBox);
        break;
    case SDir::West:
    case SDir::East:
        tryAdd(g, rng, b.minX + j, b.minY + i, b.maxZ + 1, SDir::South,
               p.depth, startBox);
        break;
    }
}

// Piece.method_14918: enqueue children per kind.
void expandPiece(Graph& g, Random& rng, int idx, const SBox& startBox) {
    // Work on a copy: tryAdd may reallocate g.pieces.
    const SPiece p = g.pieces[idx];
    switch (p.kind) {
    case SKind::Start:
    case SKind::SpiralStair:
        if (p.isStartPiece) g.forcedKind = kindIndex(SKind::FiveWay);
        attachFront(g, rng, p, 1, 1, startBox);
        break;
    case SKind::Corridor:
        attachFront(g, rng, p, 1, 1, startBox);
        if (p.leftExit) attachLeft(g, rng, p, 1, 2, startBox);
        if (p.rightExit) attachRight(g, rng, p, 1, 2, startBox);
        break;
    case SKind::PrisonHall:
    case SKind::Stairs:
    case SKind::ChestCorridor:
        attachFront(g, rng, p, 1, 1, startBox);
        break;
    case SKind::LeftTurn:
        if (p.dir == SDir::North || p.dir == SDir::East)
            attachLeft(g, rng, p, 1, 1, startBox);
        else
            attachRight(g, rng, p, 1, 1, startBox);
        break;
    case SKind::RightTurn:
        if (p.dir == SDir::North || p.dir == SDir::East)
            attachRight(g, rng, p, 1, 1, startBox);
        else
            attachLeft(g, rng, p, 1, 1, startBox);
        break;
    case SKind::SquareRoom:
        attachFront(g, rng, p, 4, 1, startBox);
        attachLeft(g, rng, p, 1, 4, startBox);
        attachRight(g, rng, p, 1, 4, startBox);
        break;
    case SKind::FiveWay: {
        int i = 3, j = 5;
        if (p.dir == SDir::West || p.dir == SDir::North) {
            i = 8 - i;
            j = 8 - j;
        }
        attachFront(g, rng, p, 5, 1, startBox);
        if (p.lowerLeft) attachLeft(g, rng, p, i, 1, startBox);
        if (p.upperLeft) attachLeft(g, rng, p, j, 7, startBox);
        if (p.lowerRight) attachRight(g, rng, p, i, 1, startBox);
        if (p.upperRight) attachRight(g, rng, p, j, 7, startBox);
        break;
    }
    case SKind::Library:
    case SKind::PortalRoom:
    case SKind::SmallCorridor:
    default:
        if (p.kind == SKind::PortalRoom) g.portalIdx = idx;
        break;
    }
}

// ---- Per-start plan (cached) ----------------------------------------

struct SPlan {
    std::vector<SPiece> pieces;
    SBox unionBox{0, 0, 0, 0, 0, 0};
    Random rng;          // post-build random state for generate()
    bool hasPortal = false;
};

const SPlan& planFor(std::int64_t seed, int startChunkX, int startChunkZ) {
    static std::mutex mutex;
    struct Key {
        std::int64_t seed; int x, z;
        bool operator==(const Key& o) const {
            return seed == o.seed && x == o.x && z == o.z;
        }
    };
    struct KeyHash {
        std::size_t operator()(const Key& k) const {
            return std::hash<std::int64_t>{}(k.seed) ^
                   (std::hash<int>{}(k.x) << 1) ^
                   (std::hash<int>{}(k.z) << 17);
        }
    };
    static std::unordered_map<Key, SPlan, KeyHash> plans;
    const Key key{seed, startChunkX, startChunkZ};
    {
        std::lock_guard<std::mutex> lock(mutex);
        auto it = plans.find(key);
        if (it != plans.end()) return it->second;
    }

    SPlan plan;
    // Java Start.initialize do-while: re-roll with i++ until a
    // PortalRoom was placed (or pieces non-empty AND portal found).
    for (int attempt = 0; attempt < 512; ++attempt) {
        gen::ChunkRandom rng;
        rng.setStructureSeed(seed + attempt, startChunkX, startChunkZ);

        Graph g;
        // Start piece: SpiralStaircase ctor — facing random horizontal,
        // box 5x11x5 at (chunkX*16+2, 64, chunkZ*16+2).
        SPiece start;
        start.kind = SKind::Start;
        start.isStartPiece = true;
        start.dir = static_cast<SDir>(rng.nextInt(4));
        start.box = {startChunkX * 16 + 2, 64, startChunkZ * 16 + 2,
                     startChunkX * 16 + 6, 74, startChunkZ * 16 + 6};
        start.depth = 0;
        start.entrance = Entrance::Opening;
        g.pieces.push_back(start);
        const SBox startBox = start.box;

        expandPiece(g, rng, 0, startBox);
        // Pending queue: Java removes a RANDOM index each iteration.
        while (!g.pending.empty()) {
            const int pick = rng.nextInt(static_cast<int>(g.pending.size()));
            const int idx = g.pending[pick];
            g.pending.erase(g.pending.begin() + pick);
            expandPiece(g, rng, idx, startBox);
        }

        // setBoundingBoxFromChildren + method_14978(seaLevel=63, rand, 10).
        SBox u = g.pieces[0].box;
        for (const auto& p : g.pieces) {
            u.minX = std::min(u.minX, p.box.minX);
            u.minY = std::min(u.minY, p.box.minY);
            u.minZ = std::min(u.minZ, p.box.minZ);
            u.maxX = std::max(u.maxX, p.box.maxX);
            u.maxY = std::max(u.maxY, p.box.maxY);
            u.maxZ = std::max(u.maxZ, p.box.maxZ);
        }
        const int height = u.maxY - u.minY + 1;
        int top = height + 1;
        if (top < 53) top += rng.nextInt(53 - top);
        const int dy = top - u.maxY;
        for (auto& p : g.pieces) {
            p.box.minY += dy;
            p.box.maxY += dy;
        }
        u.minY += dy;
        u.maxY += dy;

        const bool portal = g.portalIdx >= 0;
        if (g.pieces.size() > 1 && portal) {
            plan.pieces = std::move(g.pieces);
            plan.unionBox = u;
            plan.hasPortal = true;
            plan.rng = rng;   // Random copy keeps post-build state
            break;
        }
        if (attempt == 511) {  // safety: accept whatever we have
            plan.pieces = std::move(g.pieces);
            plan.unionBox = u;
            plan.hasPortal = portal;
            plan.rng = rng;
        }
    }

    std::lock_guard<std::mutex> lock(mutex);
    return plans.emplace(key, std::move(plan)).first->second;
}

// ---- Piece generate() bodies ----------------------------------------

void genStart(Gen& g, const SPiece& p) {
    // SpiralStaircase.generate — same for Start and Stair pieces.
    g.fillOutline(p, 0, 0, 0, 4, 10, 4, true);
    g.entrance(p, p.entrance, 1, 7, 0);
    g.entrance(p, Entrance::Opening, 1, 1, 4);
    const SB& b = g.b;
    g.add(2, 6, 1, b.stoneBricks, p);
    g.add(1, 5, 1, b.stoneBricks, p);
    g.add(1, 6, 1, b.smoothSlab, p);
    g.add(1, 5, 2, b.stoneBricks, p);
    g.add(1, 4, 3, b.stoneBricks, p);
    g.add(1, 5, 3, b.smoothSlab, p);
    g.add(2, 4, 3, b.stoneBricks, p);
    g.add(3, 3, 3, b.stoneBricks, p);
    g.add(3, 4, 3, b.smoothSlab, p);
    g.add(3, 3, 2, b.stoneBricks, p);
    g.add(3, 2, 1, b.stoneBricks, p);
    g.add(3, 3, 1, b.smoothSlab, p);
    g.add(2, 2, 1, b.stoneBricks, p);
    g.add(1, 1, 1, b.stoneBricks, p);
    g.add(1, 2, 1, b.smoothSlab, p);
    g.add(1, 1, 2, b.stoneBricks, p);
    g.add(1, 1, 3, b.smoothSlab, p);
}

void genCorridor(Gen& g, const SPiece& p) {
    g.fillOutline(p, 0, 0, 0, 4, 4, 6, true);
    g.entrance(p, p.entrance, 1, 1, 0);
    g.entrance(p, Entrance::Opening, 1, 1, 6);
    const SB& b = g.b;
    // Wall torches: EAST-facing at x=1, WEST-facing at x=3, y=2.
    g.threshold(p, 0.1f, 1, 2, 1, b.wallTorch[1]);
    g.threshold(p, 0.1f, 3, 2, 1, b.wallTorch[3]);
    g.threshold(p, 0.1f, 1, 2, 5, b.wallTorch[1]);
    g.threshold(p, 0.1f, 3, 2, 5, b.wallTorch[3]);
    if (p.leftExit)
        g.fillOutline(p, 0, 1, 2, 0, 3, 4, b.air, b.air, false);
    if (p.rightExit)
        g.fillOutline(p, 4, 1, 2, 4, 3, 4, b.air, b.air, false);
}

void genPrisonHall(Gen& g, const SPiece& p) {
    const SB& b = g.b;
    g.fillOutline(p, 0, 0, 0, 8, 4, 10, true);
    g.entrance(p, p.entrance, 1, 1, 0);
    g.fillOutline(p, 1, 1, 10, 3, 3, 10, b.air, b.air, false);
    // Pillars: randomizer variant, replaceBlocks=false (Java).
    g.fillOutline(p, 4, 1, 1, 4, 3, 1, false);
    g.fillOutline(p, 4, 1, 3, 4, 3, 3, false);
    g.fillOutline(p, 4, 1, 7, 4, 3, 7, false);
    g.fillOutline(p, 4, 1, 9, 4, 3, 9, false);
    for (int i = 1; i <= 3; ++i) {
        g.add(4, i, 4, b.bars[1 | 4], p);        // north|south
        g.add(4, i, 5, b.bars[(1 | 4) | 2], p);  // +east
        g.add(4, i, 6, b.bars[1 | 4], p);
        g.add(5, i, 5, b.bars[2 | 8], p);        // east|west
        g.add(6, i, 5, b.bars[2 | 8], p);
        g.add(7, i, 5, b.bars[2 | 8], p);
    }
    g.add(4, 3, 2, b.bars[1 | 4], p);
    g.add(4, 3, 8, b.bars[1 | 4], p);
    g.add(4, 1, 2, b.ironDoorW[0], p);
    g.add(4, 2, 2, b.ironDoorW[1], p);
    g.add(4, 1, 8, b.ironDoorW[0], p);
    g.add(4, 2, 8, b.ironDoorW[1], p);
}

void genLeftTurn(Gen& g, const SPiece& p) {
    g.fillOutline(p, 0, 0, 0, 4, 4, 4, true);
    g.entrance(p, p.entrance, 1, 1, 0);
    if (p.dir == SDir::North || p.dir == SDir::East)
        g.fillOutline(p, 0, 1, 1, 0, 3, 3, g.b.air, g.b.air, false);
    else
        g.fillOutline(p, 4, 1, 1, 4, 3, 3, g.b.air, g.b.air, false);
}

void genRightTurn(Gen& g, const SPiece& p) {
    g.fillOutline(p, 0, 0, 0, 4, 4, 4, true);
    g.entrance(p, p.entrance, 1, 1, 0);
    if (p.dir == SDir::North || p.dir == SDir::East)
        g.fillOutline(p, 4, 1, 1, 4, 3, 3, g.b.air, g.b.air, false);
    else
        g.fillOutline(p, 0, 1, 1, 0, 3, 3, g.b.air, g.b.air, false);
}

void genStairs(Gen& g, const SPiece& p) {
    g.fillOutline(p, 0, 0, 0, 4, 10, 7, true);
    g.entrance(p, p.entrance, 1, 7, 0);
    g.entrance(p, Entrance::Opening, 1, 1, 7);
    const SB& b = g.b;
    for (int i = 0; i < 6; ++i) {
        for (int x = 1; x <= 3; ++x)
            g.add(x, 6 - i, 1 + i, b.cobbleStairs, p);
        if (i < 5)
            for (int x = 1; x <= 3; ++x)
                g.add(x, 5 - i, 1 + i, b.stoneBricks, p);
    }
}

void genSpiralStair(Gen& g, const SPiece& p) { genStart(g, p); }

void genSmallCorridor(Gen& g, const SPiece& p) {
    const SB& b = g.b;
    for (int i = 0; i < p.smallLen; ++i) {
        for (int x = 0; x <= 4; ++x) {
            g.add(x, 0, i, b.stoneBricks, p);
            g.add(x, 4, i, b.stoneBricks, p);
        }
        for (int y = 1; y <= 3; ++y) {
            g.add(0, y, i, b.stoneBricks, p);
            g.add(4, y, i, b.stoneBricks, p);
            g.add(1, y, i, b.caveAir, p);
            g.add(2, y, i, b.caveAir, p);
            g.add(3, y, i, b.caveAir, p);
        }
    }
}

void genChestCorridor(Gen& g, const SPiece& p) {
    g.fillOutline(p, 0, 0, 0, 4, 4, 6, true);
    g.entrance(p, p.entrance, 1, 1, 0);
    g.entrance(p, Entrance::Opening, 1, 1, 6);
    const SB& b = g.b;
    g.fillOutline(p, 3, 1, 2, 3, 1, 4, b.stoneBricks, b.stoneBricks, false);
    g.add(3, 1, 1, b.brickSlab, p);
    g.add(3, 1, 5, b.brickSlab, p);
    g.add(3, 2, 2, b.brickSlab, p);
    g.add(3, 2, 4, b.brickSlab, p);
    for (int i = 2; i <= 4; ++i) g.add(2, 1, i, b.brickSlab, p);
    g.chest(p, 3, 2, 3);
}

void genSquareRoom(Gen& g, const SPiece& p) {
    g.fillOutline(p, 0, 0, 0, 10, 6, 10, true);
    g.entrance(p, p.entrance, 4, 1, 0);
    g.fillOutline(p, 4, 1, 10, 6, 3, 10, g.b.air, g.b.air, false);
    g.fillOutline(p, 0, 1, 4, 0, 3, 6, g.b.air, g.b.air, false);
    g.fillOutline(p, 10, 1, 4, 10, 3, 6, g.b.air, g.b.air, false);
    const SB& b = g.b;
    switch (p.roomType) {
    case 0:
        g.add(5, 1, 5, b.stoneBricks, p);
        g.add(5, 2, 5, b.stoneBricks, p);
        g.add(5, 3, 5, b.stoneBricks, p);
        g.add(4, 3, 5, b.wallTorch[3], p);  // WEST
        g.add(6, 3, 5, b.wallTorch[1], p);  // EAST
        g.add(5, 3, 4, b.wallTorch[2], p);  // SOUTH
        g.add(5, 3, 6, b.wallTorch[0], p);  // NORTH
        for (int d = -1; d <= 1; ++d) {
            g.add(4, 1, 5 + d, b.smoothSlab, p);
            g.add(6, 1, 5 + d, b.smoothSlab, p);
        }
        g.add(5, 1, 4, b.smoothSlab, p);
        g.add(5, 1, 6, b.smoothSlab, p);
        break;
    case 1:
        for (int i = 0; i < 5; ++i) {
            g.add(3, 1, 3 + i, b.stoneBricks, p);
            g.add(7, 1, 3 + i, b.stoneBricks, p);
            g.add(3 + i, 1, 3, b.stoneBricks, p);
            g.add(3 + i, 1, 7, b.stoneBricks, p);
        }
        g.add(5, 1, 5, b.stoneBricks, p);
        g.add(5, 2, 5, b.stoneBricks, p);
        g.add(5, 3, 5, b.stoneBricks, p);
        g.add(5, 4, 5, b.water, p);
        break;
    case 2: {
        for (int i = 1; i <= 9; ++i) {
            g.add(1, 3, i, b.cobble, p);
            g.add(9, 3, i, b.cobble, p);
        }
        for (int i = 1; i <= 9; ++i) {
            g.add(i, 3, 1, b.cobble, p);
            g.add(i, 3, 9, b.cobble, p);
        }
        g.add(5, 1, 4, b.cobble, p); g.add(5, 1, 6, b.cobble, p);
        g.add(5, 3, 4, b.cobble, p); g.add(5, 3, 6, b.cobble, p);
        g.add(4, 1, 5, b.cobble, p); g.add(6, 1, 5, b.cobble, p);
        g.add(4, 3, 5, b.cobble, p); g.add(6, 3, 5, b.cobble, p);
        for (int i = 1; i <= 3; ++i) {
            g.add(4, i, 4, b.cobble, p); g.add(6, i, 4, b.cobble, p);
            g.add(4, i, 6, b.cobble, p); g.add(6, i, 6, b.cobble, p);
        }
        g.add(5, 3, 5, b.torch, p);
        for (int i = 2; i <= 8; ++i) {
            g.add(2, 3, i, b.planks, p);
            g.add(3, 3, i, b.planks, p);
            if (i <= 3 || i >= 7)
                for (int x = 4; x <= 6; ++x) g.add(x, 3, i, b.planks, p);
            g.add(7, 3, i, b.planks, p);
            g.add(8, 3, i, b.planks, p);
        }
        g.add(9, 1, 3, b.ladder[3], p);  // WEST
        g.add(9, 2, 3, b.ladder[3], p);
        g.add(9, 3, 3, b.ladder[3], p);
        g.chest(p, 3, 4, 8);
        break;
    }
    default: break;
    }
}

void genFiveWay(Gen& g, const SPiece& p) {
    g.fillOutline(p, 0, 0, 0, 9, 8, 10, true);
    g.entrance(p, p.entrance, 4, 3, 0);
    const SB& b = g.b;
    if (p.lowerLeft)
        g.fillOutline(p, 0, 3, 1, 0, 5, 3, b.air, b.air, false);
    if (p.lowerRight)
        g.fillOutline(p, 9, 3, 1, 9, 5, 3, b.air, b.air, false);
    if (p.upperLeft)
        g.fillOutline(p, 0, 5, 7, 0, 7, 9, b.air, b.air, false);
    if (p.upperRight)
        g.fillOutline(p, 9, 5, 7, 9, 7, 9, b.air, b.air, false);
    g.fillOutline(p, 5, 1, 10, 7, 3, 10, b.air, b.air, false);
    g.fillOutline(p, 1, 2, 1, 8, 2, 6, false);
    g.fillOutline(p, 4, 1, 5, 4, 4, 9, false);
    g.fillOutline(p, 8, 1, 5, 8, 4, 9, false);
    g.fillOutline(p, 1, 4, 7, 3, 4, 9, false);
    g.fillOutline(p, 1, 3, 5, 3, 3, 6, false);
    g.fillOutline(p, 1, 3, 4, 3, 3, 4, b.smoothSlab, b.smoothSlab, false);
    g.fillOutline(p, 1, 4, 6, 3, 4, 6, b.smoothSlab, b.smoothSlab, false);
    g.fillOutline(p, 5, 1, 7, 7, 1, 8, false);
    g.fillOutline(p, 5, 1, 9, 7, 1, 9, b.smoothSlab, b.smoothSlab, false);
    g.fillOutline(p, 5, 2, 7, 7, 2, 7, b.smoothSlab, b.smoothSlab, false);
    g.fillOutline(p, 4, 5, 7, 4, 5, 9, b.smoothSlab, b.smoothSlab, false);
    g.fillOutline(p, 8, 5, 7, 8, 5, 9, b.smoothSlab, b.smoothSlab, false);
    g.fillOutline(p, 5, 5, 7, 7, 5, 9, slabDoubleId(), slabDoubleId(), false);
    // Wall torch SOUTH at (6,5,6): Java FACING SOUTH -> our kDir[2].
    g.add(6, 5, 6, b.wallTorch[2], p);
}

void genLibrary(Gen& g, const SPiece& p) {
    const SB& b = g.b;
    const int i = p.tall ? 11 : 6;
    g.fillOutline(p, 0, 0, 0, 13, i - 1, 14, true);
    g.entrance(p, p.entrance, 4, 1, 0);
    g.cobwebs(p, 2, 1, 1, 11, 4, 13);
    for (int l = 1; l <= 13; ++l) {
        if ((l - 1) % 4 == 0) {
            g.fillOutline(p, 1, 1, l, 1, 4, l, b.planks, b.planks, false);
            g.fillOutline(p, 12, 1, l, 12, 4, l, b.planks, b.planks, false);
            g.add(2, 3, l, b.wallTorch[1], p);   // EAST
            g.add(11, 3, l, b.wallTorch[3], p);  // WEST
            if (p.tall) {
                g.fillOutline(p, 1, 6, l, 1, 9, l, b.planks, b.planks, false);
                g.fillOutline(p, 12, 6, l, 12, 9, l, b.planks, b.planks, false);
            }
            continue;
        }
        g.fillOutline(p, 1, 1, l, 1, 4, l, b.bookshelf, b.bookshelf, false);
        g.fillOutline(p, 12, 1, l, 12, 4, l, b.bookshelf, b.bookshelf, false);
        if (p.tall) {
            g.fillOutline(p, 1, 6, l, 1, 9, l, b.bookshelf, b.bookshelf, false);
            g.fillOutline(p, 12, 6, l, 12, 9, l, b.bookshelf, b.bookshelf, false);
        }
    }
    for (int l = 3; l < 12; l += 2) {
        g.fillOutline(p, 3, 1, l, 4, 3, l, b.bookshelf, b.bookshelf, false);
        g.fillOutline(p, 6, 1, l, 7, 3, l, b.bookshelf, b.bookshelf, false);
        g.fillOutline(p, 9, 1, l, 10, 3, l, b.bookshelf, b.bookshelf, false);
    }
    if (p.tall) {
        g.fillOutline(p, 1, 5, 1, 3, 5, 13, b.planks, b.planks, false);
        g.fillOutline(p, 10, 5, 1, 12, 5, 13, b.planks, b.planks, false);
        g.fillOutline(p, 4, 5, 1, 9, 5, 2, b.planks, b.planks, false);
        g.fillOutline(p, 4, 5, 12, 9, 5, 13, b.planks, b.planks, false);
        g.add(9, 5, 11, b.planks, p);
        g.add(8, 5, 11, b.planks, p);
        g.add(9, 5, 10, b.planks, p);
        // Oak fence rails (n|s = 1|4 = 5, e|w = 2|8 = 10).
        const std::uint16_t fenceNS = b.fence[1 | 4];
        const std::uint16_t fenceEW = b.fence[2 | 8];
        g.fillOutline(p, 3, 6, 3, 3, 6, 11, fenceNS, fenceNS, false);
        g.fillOutline(p, 10, 6, 3, 10, 6, 9, fenceNS, fenceNS, false);
        g.fillOutline(p, 4, 6, 2, 9, 6, 2, fenceEW, fenceEW, false);
        g.fillOutline(p, 4, 6, 12, 7, 6, 12, fenceEW, fenceEW, false);
        // Corner fences: Java N+E, S+E, N+W masks.
        g.add(3, 6, 2, b.fence[1 | 2], p);        // N+E
        g.add(3, 6, 12, b.fence[4 | 2], p);       // S+E
        g.add(10, 6, 2, b.fence[1 | 8], p);       // N+W
        for (int m = 0; m <= 2; ++m) {
            g.add(8 + m, 6, 12 - m, b.fence[4 | 8], p);   // S+W
            if (m == 2) continue;
            g.add(8 + m, 6, 11 - m, b.fence[1 | 2], p);   // N+E
        }
        // Ladder SOUTH at x=10, z=13, y1..7.
        for (int y = 1; y <= 7; ++y) g.add(10, y, 13, b.ladder[2], p);
        // Second-floor balcony fence posts (Java lines 494-508).
        const std::uint16_t fE = b.fence[2], fW = b.fence[8];
        const std::uint16_t fAll = b.fence[15];
        g.add(6, 9, 7, fE, p);
        g.add(7, 9, 7, fW, p);
        g.add(6, 8, 7, fE, p);
        g.add(7, 8, 7, fW, p);
        g.add(6, 7, 7, fAll, p);
        g.add(7, 7, 7, fAll, p);
        g.add(5, 7, 7, fE, p);
        g.add(8, 7, 7, fW, p);
        g.add(6, 7, 6, b.fence[1 | 2], p);   // N+E
        g.add(6, 7, 8, b.fence[4 | 2], p);   // S+E
        g.add(7, 7, 6, b.fence[1 | 8], p);   // N+W
        g.add(7, 7, 8, b.fence[4 | 8], p);   // S+W
        // Second-floor railing torches (Java places plain TORCH).
        g.add(5, 8, 7, b.torch, p);
        g.add(8, 8, 7, b.torch, p);
        g.add(6, 8, 6, b.torch, p);
        g.add(6, 8, 8, b.torch, p);
        g.add(7, 8, 6, b.torch, p);
        g.add(7, 8, 8, b.torch, p);
    }
    g.chest(p, 3, 3, 5);
    if (p.tall) {
        g.add(12, 9, 1, b.air, p);
        g.chest(p, 12, 8, 1);
    }
}

void genPortalRoom(Gen& g, const SPiece& p) {
    g.fillOutline(p, 0, 0, 0, 10, 7, 15, false);
    g.entrance(p, Entrance::Grates, 4, 1, 0);
    const SB& b = g.b;
    g.fillOutline(p, 1, 6, 1, 1, 6, 14, false);
    g.fillOutline(p, 9, 6, 1, 9, 6, 14, false);
    g.fillOutline(p, 2, 6, 1, 8, 6, 2, false);
    g.fillOutline(p, 2, 6, 14, 8, 6, 14, false);
    g.fillOutline(p, 1, 1, 1, 2, 1, 4, false);
    g.fillOutline(p, 8, 1, 1, 9, 1, 4, false);
    g.fillOutline(p, 1, 1, 1, 1, 1, 3, b.lava, b.lava, false);
    g.fillOutline(p, 9, 1, 1, 9, 1, 3, b.lava, b.lava, false);
    g.fillOutline(p, 3, 1, 8, 7, 1, 12, false);
    g.fillOutline(p, 4, 1, 9, 6, 1, 11, b.lava, b.lava, false);
    // Iron bars: N|S connections on x=0/10 walls, E|W on z=15 wall.
    const std::uint16_t barsNS = b.bars[1 | 4];
    const std::uint16_t barsEW = b.bars[2 | 8];
    for (int j = 3; j < 14; j += 2) {
        g.fillOutline(p, 0, 3, j, 0, 4, j, barsNS, barsNS, false);
        g.fillOutline(p, 10, 3, j, 10, 4, j, barsNS, barsNS, false);
    }
    for (int j = 2; j < 9; j += 2)
        g.fillOutline(p, j, 3, 15, j, 4, 15, barsEW, barsEW, false);
    // Stone brick stair steps (facing north) up to the portal.
    for (int k = 4; k <= 6; ++k) {
        g.add(k, 1, 4, b.brickStairs, p);
        g.add(k, 2, 5, b.brickStairs, p);
        g.add(k, 3, 6, b.brickStairs, p);
    }
    // 12 end portal frames, eye = nextFloat() > 0.9 (10% each).
    bool allEyes = true;
    bool eyes[12];
    for (int i = 0; i < 12; ++i) {
        eyes[i] = g.rng.nextFloat() > 0.9f;
        allEyes = allEyes && eyes[i];
    }
    // facing: SDir order {north,east,south,west} -> frame index f*2+eye.
    // Java: north row z=8, south row z=12, east col x=3, west col x=7.
    auto frame = [&](int x, int y, int z, SDir f, int slot) {
        g.add(x, y, z, b.frame[static_cast<int>(f) * 2 + (eyes[slot] ? 1 : 0)], p);
    };
    frame(4, 3, 8, SDir::North, 0); frame(5, 3, 8, SDir::North, 1);
    frame(6, 3, 8, SDir::North, 2);
    frame(4, 3, 12, SDir::South, 3); frame(5, 3, 12, SDir::South, 4);
    frame(6, 3, 12, SDir::South, 5);
    frame(3, 3, 9, SDir::East, 6); frame(3, 3, 10, SDir::East, 7);
    frame(3, 3, 11, SDir::East, 8);
    frame(7, 3, 9, SDir::West, 9); frame(7, 3, 10, SDir::West, 10);
    frame(7, 3, 11, SDir::West, 11);
    if (allEyes) {
        for (int x = 4; x <= 6; ++x)
            for (int z = 9; z <= 11; ++z)
                g.add(x, 3, z, b.endPortal, p);
    }
    // Silverfish spawner at local (5,3,6) — centre of the room.
    {
        const int wx = applyX(p, 5, 6), wy = applyY(p, 3), wz = applyZ(p, 5, 6);
        if (g.v.inChunk(wx, wy, wz))
            g.v.set(wx, wy, wz, b.silverfishSpawner);
    }
}

void generatePiece(Gen& g, const SPiece& p) {
    switch (p.kind) {
    case SKind::Start:
    case SKind::SpiralStair: genSpiralStair(g, p); break;
    case SKind::Corridor:     genCorridor(g, p); break;
    case SKind::PrisonHall:   genPrisonHall(g, p); break;
    case SKind::LeftTurn:     genLeftTurn(g, p); break;
    case SKind::RightTurn:    genRightTurn(g, p); break;
    case SKind::SquareRoom:   genSquareRoom(g, p); break;
    case SKind::Stairs:       genStairs(g, p); break;
    case SKind::FiveWay:      genFiveWay(g, p); break;
    case SKind::ChestCorridor:genChestCorridor(g, p); break;
    case SKind::Library:      genLibrary(g, p); break;
    case SKind::PortalRoom:   genPortalRoom(g, p); break;
    case SKind::SmallCorridor:genSmallCorridor(g, p); break;
    }
}

} // namespace

// StrongholdFeature.initialize(): positions are placed on expanding
// rings — angle steps by 2pi/k while k (positions per ring) grows.
const std::vector<StrongholdGenerator::StartChunk>&
StrongholdGenerator::startChunks(std::int64_t worldSeed) {
    static std::mutex mutex;
    static std::unordered_map<std::int64_t,
        std::vector<StrongholdGenerator::StartChunk>> cache;
    std::lock_guard<std::mutex> lock(mutex);
    auto it = cache.find(worldSeed);
    if (it != cache.end()) return it->second;

    std::vector<StartChunk> out;
    out.reserve(kStrongholdCount);
    Random rng(worldSeed);
    double angle = rng.nextDouble() * kTwoPi;
    int ringIndex = 0;   // Java 'o'
    int inRing = 0;      // Java 'n'
    int ringSize = kStrongholdSpread;  // Java 'k'
    for (int p = 0; p < kStrongholdCount; ++p) {
        const double dist =
            static_cast<double>(4 * kStrongholdDistance +
                                kStrongholdDistance * ringIndex * 6) +
            (rng.nextDouble() - 0.5) * kStrongholdDistance * 2.5;
        const int bx = static_cast<int>(std::floor(std::cos(angle) * dist + 0.5));
        const int bz = static_cast<int>(std::floor(std::sin(angle) * dist + 0.5));
        out.push_back({StructureFeature::floorDiv(bx, 16),
                       StructureFeature::floorDiv(bz, 16)});

        angle += kTwoPi / ringSize;
        if (++inRing != ringSize) continue;
        inRing = 0;
        ringSize += 2 * ringSize / (++ringIndex + 1);
        ringSize = std::min(ringSize, kStrongholdCount - p);
        angle += rng.nextDouble() * kTwoPi;
    }
    return cache.emplace(worldSeed, std::move(out)).first->second;
}

bool StrongholdGenerator::isStartChunk(std::int64_t worldSeed,
                                       int chunkX, int chunkZ) {
    for (const auto& s : startChunks(worldSeed))
        if (s.x == chunkX && s.z == chunkZ) return true;
    return false;
}

void StrongholdGenerator::generate(StructureContext& context) {
    Vol v{context};
    // Java runs this once per 16x16 chunk with that chunk's population
    // random and chunk BlockBox. Snapshot paths may pass a multi-chunk
    // region, so iterate every covered chunk column the same way.
    const int cx0 = StructureFeature::floorDiv(context.originX, 16);
    const int cx1 = StructureFeature::floorDiv(context.originX + context.width - 1, 16);
    const int cz0 = StructureFeature::floorDiv(context.originZ, 16);
    const int cz1 = StructureFeature::floorDiv(context.originZ + context.depth - 1, 16);
    for (const auto& start : startChunks(context.worldSeed)) {
        const SPlan* plan = nullptr;
        for (int cz = cz0; cz <= cz1 && !plan; ++cz)
            for (int cx = cx0; cx <= cx1; ++cx)
                if (std::abs(cx - start.x) <= kFootprintChunks &&
                    std::abs(cz - start.z) <= kFootprintChunks) {
                    plan = &planFor(context.worldSeed, start.x, start.z);
                    break;
                }
        if (!plan) continue;
        for (int cz = cz0; cz <= cz1; ++cz) {
            for (int cx = cx0; cx <= cx1; ++cx) {
                if (std::abs(cx - start.x) > kFootprintChunks ||
                    std::abs(cz - start.z) > kFootprintChunks)
                    continue;
                // Java StructureFeature.generate passes the chunk's
                // population random (setPopulationSeed) to every piece's
                // generate(); selection is XZ-only vs the full-height box.
                gen::ChunkRandom rng;
                rng.setSeed(context.worldSeed, cx, cz);
                v.clipX0 = cx * 16;      v.clipX1 = cx * 16 + 15;
                v.clipZ0 = cz * 16;      v.clipZ1 = cz * 16 + 15;
                for (const auto& p : plan->pieces) {
                    const SBox& b = p.box;
                    if (b.maxX < v.clipX0 || b.minX > v.clipX1 ||
                        b.maxZ < v.clipZ0 || b.minZ > v.clipZ1)
                        continue;
                    Gen g{v, rng};
                    generatePiece(g, p);
                }
            }
        }
    }
}

} // namespace world::structure
