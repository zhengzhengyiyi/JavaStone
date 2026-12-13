#include "world/structure/OceanMonumentGenerator.h"

#include "world/structure/TemplateFeature.h"
#include "block/Blocks.h"
#include "util/Random.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>
#include <functional>

namespace world::structure {
namespace {

// Direction ids match Java Direction.getId(): DOWN=0 UP=1 NORTH=2 SOUTH=3
// WEST=4 EAST=5. Opposite is always id ^ 1.
enum DirId : int { kDown = 0, kUp = 1, kNorth = 2, kSouth = 3, kWest = 4, kEast = 5 };

// Java BlockBox — inclusive min/max.
struct Box {
    int minX = 0, minY = 0, minZ = 0, maxX = 0, maxY = 0, maxZ = 0;
    void offset(int x, int y, int z) {
        minX += x; minY += y; minZ += z;
        maxX += x; maxY += y; maxZ += z;
    }
    bool contains(int x, int y, int z) const {
        return x >= minX && x <= maxX && y >= minY && y <= maxY &&
               z >= minZ && z <= maxZ;
    }
    bool intersects(const Box& o) const {
        return maxX >= o.minX && minX <= o.maxX && maxZ >= o.minZ &&
               minZ <= o.maxZ && maxY >= o.minY && minY <= o.maxY;
    }
    bool intersectsXZ(int x1, int z1, int x2, int z2) const {
        return maxX >= x1 && minX <= x2 && maxZ >= z1 && minZ <= z2;
    }
    static Box create(int x1, int y1, int z1, int x2, int y2, int z2) {
        return {std::min(x1, x2), std::min(y1, y2), std::min(z1, z2),
                std::max(x1, x2), std::max(y1, y2), std::max(z1, z2)};
    }
};

// OceanMonumentGenerator.PieceSetting — one cell of the 5x3x5 room grid.
struct Setting {
    int roomIndex;
    Setting* neighbors[6] = {};
    bool presence[6] = {};
    bool used = false;
    bool cycleFlag = false;   // field_14484
    int cycleId = 0;          // field_14483

    Setting() = default;
    explicit Setting(int index) : roomIndex(index) {}

    void setNeighbor(int dir, Setting* other) {
        neighbors[dir] = other;
        other->neighbors[dir ^ 1] = this;
    }
    void checkStates() {
        for (int i = 0; i < 6; ++i) presence[i] = neighbors[i] != nullptr;
    }
    bool markCycle(int id) {  // method_14783
        if (cycleFlag) return true;
        cycleId = id;
        for (int j = 0; j < 6; ++j) {
            if (neighbors[j] == nullptr || !presence[j] ||
                neighbors[j]->cycleId == id ||
                !neighbors[j]->markCycle(id))
                continue;
            return true;
        }
        return false;
    }
    bool aboveLevelThree() const { return roomIndex >= 75; }
    int countNeighbors() const {
        int n = 0;
        for (int j = 0; j < 6; ++j) if (presence[j]) ++n;
        return n;
    }
};

struct MonumentGen;

enum class PieceKind {
    Base, Entry, CoreRoom, WingRoom, Penthouse,
    DoubleYZ, DoubleXY, DoubleZ, DoubleX, DoubleY,
    SimpleTop, Simple,
};

// OceanMonumentGenerator.Piece — a structure piece whose local coordinates
// are mapped through `facing` + `box` into world space (Java
// applyX/Y/ZTransform). All monument blocks are stateless, so Java's
// mirror/rotation state transforms are no-ops here.
struct Piece {
    PieceKind kind = PieceKind::Base;
    int facing = kNorth;
    Box box;
    Setting* setting = nullptr;
    int wingKind = 0;    // WingRoom field_14481 = seed & 1
    int simpleKind = 0;  // SimpleRoom field_14480 = rng.nextInt(3)
    MonumentGen* g = nullptr;

    int tx(int x, int z) const {          // applyXTransform(x, z)
        switch (facing) {
            case kNorth: case kSouth: return box.minX + x;
            case kWest: return box.maxX - z;
            case kEast: return box.minX + z;
        }
        return x;
    }
    int ty(int y) const { return box.minY + y; }
    int tz(int x, int z) const {          // applyZTransform(x, z)
        switch (facing) {
            case kNorth: return box.maxZ - z;
            case kSouth: return box.minZ + z;
            case kWest: case kEast: return box.minZ + x;
        }
        return z;
    }

    void addBlock(int x, int y, int z, std::uint16_t s);
    std::uint16_t getBlockAt(int x, int y, int z);
    void fillOutline(int x1, int y1, int z1, int x2, int y2, int z2,
                     std::uint16_t outline, std::uint16_t inside);
    void setAirAndWater(int x1, int y1, int z1, int x2, int y2, int z2);
    void floorPattern(int i, int j, bool bl);   // method_14774
    void fillDown(int x, int y, int z, std::uint16_t s);  // method_14936
    void fillWaterOnly(int x1, int y1, int z1, int x2, int y2, int z2,
                       std::uint16_t s);                     // method_14771
    bool visible(int x1, int z1, int x2, int z2) const;     // method_14775

    void gen();
    void genEntry();
    void genCore();
    void genWing();
    void genPenthouse();
    void genDoubleYZ();
    void genDoubleXY();
    void genDoubleZ();
    void genDoubleX();
    void genDoubleY();
    void genSimpleTop();
    void genSimple();
    void genBase();
    void towerSection(bool bl, int i);   // method_14761
    void gallerySection();               // method_14763
    void facadeSection();                // method_14762
    void rotundaSection();               // method_14765
    void cloisterSection();              // method_14764
    void promenadeSection();             // method_14766
    void sanctumSection();               // method_14767
};

struct MonumentGen {
    StructureContext& context;
    ::Random& rng;
    Box clip;  // current chunk volume in world coords

    std::uint16_t prismarine, prismarineBricks, darkPrismarine;
    std::uint16_t seaLantern, goldBlock, water, air, wetSponge;
    std::uint16_t ice, packedIce, blueIce, lava;

    Piece base;
    std::vector<Piece> pieces;
    // Room-graph state (method_14760 products)
    Setting cells[75];
    bool present[75] = {};
    Setting pseudoUp{1003}, pseudoS1{1001}, pseudoS2{1002};
    Setting* entrySetting = nullptr;   // field_14464
    Setting* coreSetting = nullptr;    // field_14466

    MonumentGen(StructureContext& c, ::Random& r)
        : context(c), rng(r) {
        for (int i = 0; i < 75; ++i) cells[i] = Setting(i);
        clip = {c.originX, c.minY, c.originZ,
                c.originX + c.width - 1, c.minY + c.height - 1,
                c.originZ + c.depth - 1};
        auto id = [](const char* n) {
            return static_cast<std::uint16_t>(
                block::Blocks::stateId(n, {}));
        };
        prismarine = id("prismarine");
        prismarineBricks = id("prismarine_bricks");
        darkPrismarine = id("dark_prismarine");
        seaLantern = id("sea_lantern");
        goldBlock = id("gold_block");
        water = id("water");
        air = id("air");
        wetSponge = id("wet_sponge");
        ice = id("ice");
        packedIce = id("packed_ice");
        blueIce = id("blue_ice");
        lava = id("lava");
        base.g = this;
    }

    static int getIndex(int x, int y, int z) { return y * 25 + z * 5 + x; }

    std::uint16_t getWorld(int wx, int wy, int wz) const {
        const int lx = wx - context.originX;
        const int lz = wz - context.originZ;
        const int ly = wy - context.minY;
        if (lx < 0 || lx >= context.width || lz < 0 || lz >= context.depth ||
            ly < 0 || ly >= context.height)
            return air;
        return context.blocks[(static_cast<std::size_t>(ly) * context.depth + lz) *
                                  context.width + lx];
    }
    void setWorld(int wx, int wy, int wz, std::uint16_t id_) {
        const int lx = wx - context.originX;
        const int lz = wz - context.originZ;
        const int ly = wy - context.minY;
        if (lx < 0 || lx >= context.width || lz < 0 || lz >= context.depth ||
            ly < 0 || ly >= context.height)
            return;
        context.blocks[(static_cast<std::size_t>(ly) * context.depth + lz) *
                            context.width + lx] = id_;
    }

    std::vector<Setting*> buildGraph();
    void build(int startWorldX, int startWorldZ);
    int baseTx(int x, int z) const { return base.tx(x, z); }
    int baseTz(int x, int z) const { return base.tz(x, z); }
};

// ---------------------------------------------------------------------
// Piece helpers
// ---------------------------------------------------------------------

void Piece::addBlock(int x, int y, int z, std::uint16_t s) {
    const int wx = tx(x, z), wy = ty(y), wz = tz(x, z);
    if (!g->clip.contains(wx, wy, wz)) return;
    g->setWorld(wx, wy, wz, s);
}

std::uint16_t Piece::getBlockAt(int x, int y, int z) {
    const int wx = tx(x, z), wy = ty(y), wz = tz(x, z);
    if (!g->clip.contains(wx, wy, wz)) return g->air;
    return g->getWorld(wx, wy, wz);
}

void Piece::fillOutline(int x1, int y1, int z1, int x2, int y2, int z2,
                        std::uint16_t outline, std::uint16_t inside) {
    for (int y = y1; y <= y2; ++y)
        for (int x = x1; x <= x2; ++x)
            for (int z = z1; z <= z2; ++z)
                addBlock(x, y, z,
                         (y == y1 || y == y2 || x == x1 || x == x2 ||
                          z == z1 || z == z2) ? outline : inside);
}

void Piece::setAirAndWater(int x1, int y1, int z1, int x2, int y2, int z2) {
    for (int y = y1; y <= y2; ++y) {
        for (int x = x1; x <= x2; ++x) {
            for (int z = z1; z <= z2; ++z) {
                const std::uint16_t cur = getBlockAt(x, y, z);
                if (cur == g->ice || cur == g->packedIce || cur == g->blueIce ||
                    cur == g->water)
                    continue;
                if (ty(y) >= 63 && cur != g->water)
                    addBlock(x, y, z, g->air);
                else
                    addBlock(x, y, z, g->water);
            }
        }
    }
}

void Piece::floorPattern(int i, int j, bool bl) {  // method_14774
    if (bl) {
        fillOutline(i + 0, 0, j + 0, i + 2, 0, j + 7, g->prismarine, g->prismarine);
        fillOutline(i + 5, 0, j + 0, i + 7, 0, j + 7, g->prismarine, g->prismarine);
        fillOutline(i + 3, 0, j + 0, i + 4, 0, j + 2, g->prismarine, g->prismarine);
        fillOutline(i + 3, 0, j + 5, i + 4, 0, j + 7, g->prismarine, g->prismarine);
        fillOutline(i + 3, 0, j + 2, i + 4, 0, j + 2, g->prismarineBricks, g->prismarineBricks);
        fillOutline(i + 3, 0, j + 5, i + 4, 0, j + 5, g->prismarineBricks, g->prismarineBricks);
        fillOutline(i + 2, 0, j + 3, i + 2, 0, j + 4, g->prismarineBricks, g->prismarineBricks);
        fillOutline(i + 5, 0, j + 3, i + 5, 0, j + 4, g->prismarineBricks, g->prismarineBricks);
    } else {
        fillOutline(i + 0, 0, j + 0, i + 7, 0, j + 7, g->prismarine, g->prismarine);
    }
}

void Piece::fillDown(int x, int y, int z, std::uint16_t s) {  // method_14936
    const int wx = tx(x, z), wz = tz(x, z);
    int wy = ty(y);
    if (!g->clip.contains(wx, wy, wz)) return;
    while (wy > 1) {
        const std::uint16_t cur = g->getWorld(wx, wy, wz);
        if (cur != g->air && cur != g->water && cur != g->lava) break;
        g->setWorld(wx, wy, wz, s);
        --wy;
    }
}

void Piece::fillWaterOnly(int x1, int y1, int z1, int x2, int y2, int z2,
                          std::uint16_t s) {  // method_14771
    for (int y = y1; y <= y2; ++y)
        for (int x = x1; x <= x2; ++x)
            for (int z = z1; z <= z2; ++z)
                if (getBlockAt(x, y, z) == g->water)
                    addBlock(x, y, z, s);
}

bool Piece::visible(int x1, int z1, int x2, int z2) const {  // method_14775
    const int ax = tx(x1, z1), az = tz(x1, z1);
    const int bx = tx(x2, z2), bz = tz(x2, z2);
    return g->clip.intersectsXZ(std::min(ax, bx), std::min(az, bz),
                                std::max(ax, bx), std::max(az, bz));
}

void Piece::gen() {
    switch (kind) {
        case PieceKind::Entry: genEntry(); break;
        case PieceKind::CoreRoom: genCore(); break;
        case PieceKind::WingRoom: genWing(); break;
        case PieceKind::Penthouse: genPenthouse(); break;
        case PieceKind::DoubleYZ: genDoubleYZ(); break;
        case PieceKind::DoubleXY: genDoubleXY(); break;
        case PieceKind::DoubleZ: genDoubleZ(); break;
        case PieceKind::DoubleX: genDoubleX(); break;
        case PieceKind::DoubleY: genDoubleY(); break;
        case PieceKind::SimpleTop: genSimpleTop(); break;
        case PieceKind::Simple: genSimple(); break;
        case PieceKind::Base: genBase(); break;
    }
}

// ---------------------------------------------------------------------
// Room graph (Base.method_14760)
// ---------------------------------------------------------------------

std::vector<Setting*> MonumentGen::buildGraph() {
    auto mark = [&](int x, int y, int z) {
        present[getIndex(x, y, z)] = true;
    };
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 4; ++j) mark(i, 0, j);
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 4; ++j) mark(i, 1, j);
    for (int i = 1; i < 4; ++i)
        for (int j = 0; j < 2; ++j) mark(i, 2, j);

    // Neighbor wiring — Direction.values() order DOWN,UP,NORTH,SOUTH,WEST,EAST.
    static const int dOff[6][3] = {
        {0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}};
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 5; ++j)
            for (int k = 0; k < 3; ++k) {
                const int l = getIndex(i, k, j);
                if (!present[l]) continue;
                for (int d = 0; d < 6; ++d) {
                    const int m = i + dOff[d][0];
                    const int n = k + dOff[d][1];
                    const int o = j + dOff[d][2];
                    if (m < 0 || m >= 5 || o < 0 || o >= 5 || n < 0 || n >= 3)
                        continue;
                    const int p = getIndex(m, n, o);
                    if (!present[p]) continue;
                    cells[l].setNeighbor(o == j ? d : (d ^ 1), &cells[p]);
                }
            }

    // Pseudo settings: 1003 above (2,2,0), 1001 south of (0,1,0),
    // 1002 south of (4,1,0).
    const int kTwoZeroZero = getIndex(2, 0, 0);   // 2
    const int kTwoTwoZero = getIndex(2, 2, 0);    // 52
    const int kZeroOneZero = getIndex(0, 1, 0);   // 25
    const int kFourOneZero = getIndex(4, 1, 0);   // 29
    cells[kTwoTwoZero].setNeighbor(kUp, &pseudoUp);
    cells[kZeroOneZero].setNeighbor(kSouth, &pseudoS1);
    cells[kFourOneZero].setNeighbor(kSouth, &pseudoS2);
    pseudoUp.used = true;
    pseudoS1.used = true;
    pseudoS2.used = true;

    entrySetting = &cells[kTwoZeroZero];
    entrySetting->cycleFlag = true;  // field_14484

    coreSetting = &cells[getIndex(rng.nextInt(4), 0, 2)];
    coreSetting->used = true;
    auto markUsed = [](Setting* s) { if (s) s->used = true; };
    markUsed(coreSetting->neighbors[kEast]);
    markUsed(coreSetting->neighbors[kNorth]);
    if (coreSetting->neighbors[kEast])
        markUsed(coreSetting->neighbors[kEast]->neighbors[kNorth]);
    markUsed(coreSetting->neighbors[kUp]);
    if (coreSetting->neighbors[kEast])
        markUsed(coreSetting->neighbors[kEast]->neighbors[kUp]);
    if (coreSetting->neighbors[kNorth])
        markUsed(coreSetting->neighbors[kNorth]->neighbors[kUp]);
    if (coreSetting->neighbors[kEast] &&
        coreSetting->neighbors[kEast]->neighbors[kNorth])
        markUsed(coreSetting->neighbors[kEast]->neighbors[kNorth]->neighbors[kUp]);

    std::vector<Setting*> list;
    for (int i = 0; i < 75; ++i)
        if (present[i]) {
            cells[i].checkStates();
            list.push_back(&cells[i]);
        }
    pseudoUp.checkStates();

    // Collections.shuffle(list, random)
    for (int i = static_cast<int>(list.size()); i > 1; --i) {
        const int j = rng.nextInt(i);
        std::swap(list[i - 1], list[j]);
    }

    int q = 1;
    for (Setting* s : list) {
        int r = 0;
        for (int m = 0; r < 2 && m < 5; ++m) {
            const int n = rng.nextInt(6);
            if (!s->presence[n]) continue;
            const int o = n ^ 1;
            s->presence[n] = false;
            s->neighbors[n]->presence[o] = false;
            if (s->markCycle(q++) && s->neighbors[n]->markCycle(q++)) {
                ++r;
                continue;
            }
            s->presence[n] = true;
            s->neighbors[n]->presence[o] = true;
        }
    }
    list.push_back(&pseudoUp);
    list.push_back(&pseudoS1);
    list.push_back(&pseudoS2);
    return list;
}

// ---------------------------------------------------------------------
// Base construction — OceanMonumentGenerator.Base ctor + Start.method_16588
// ---------------------------------------------------------------------

namespace {

// Room-piece ctor: Piece(type, 1, direction, setting, j, k, l) + grid offset.
Piece makeRoomPiece(MonumentGen& g, PieceKind kind, int dir, Setting* s,
                    int j, int k, int l, int simpleKind = 0) {
    Piece p;
    p.kind = kind;
    p.facing = dir;
    p.setting = s;
    p.simpleKind = simpleKind;
    p.g = &g;
    Box b = (dir == kNorth || dir == kSouth)
                ? Box{0, 0, 0, j * 8 - 1, k * 4 - 1, l * 8 - 1}
                : Box{0, 0, 0, l * 8 - 1, k * 4 - 1, j * 8 - 1};
    const int n = s->roomIndex % 5;
    const int o = (s->roomIndex / 5) % 5;
    const int q = s->roomIndex / 25;
    switch (dir) {
        case kNorth: b.offset(n * 8, q * 4, -(o + l) * 8 + 1); break;
        case kSouth: b.offset(n * 8, q * 4, o * 8); break;
        case kWest:  b.offset(-(o + l) * 8 + 1, q * 4, n * 8); break;
        default:     b.offset(o * 8, q * 4, n * 8); break;
    }
    p.box = b;
    return p;
}

// (j, k, l) ctor args per PieceKind, indexed by enum value.
const int kRoomSizes[13][3] = {
    {0,0,0},  // Base
    {1,1,1},  // Entry
    {2,2,2},  // CoreRoom
    {0,0,0},  // WingRoom (explicit box)
    {0,0,0},  // Penthouse (explicit box)
    {1,2,2},  // DoubleYZ
    {2,2,1},  // DoubleXY
    {1,1,2},  // DoubleZ
    {2,1,1},  // DoubleX
    {1,2,1},  // DoubleY
    {1,1,1},  // SimpleTop
    {1,1,1},  // Simple
    {0,0,0},
};

} // namespace

void MonumentGen::build(int startWorldX, int startWorldZ) {
    // OceanMonumentFeature.Start.method_16588
    const int i = startWorldX - 29;
    const int j = startWorldZ - 29;
    static const int kHorizontal[4] = {kNorth, kEast, kSouth, kWest};
    const int dir = kHorizontal[rng.nextInt(4)];

    base.kind = PieceKind::Base;
    base.facing = dir;
    base.box = {i, 39, j, i + 57, 61, j + 57};
    base.g = this;

    auto list = buildGraph();

    // Java Base ctor
    entrySetting->used = true;
    pieces.push_back(makeRoomPiece(*this, PieceKind::Entry, dir,
                                   entrySetting, 1, 1, 1));
    pieces.push_back(makeRoomPiece(*this, PieceKind::CoreRoom, dir,
                                   coreSetting, 2, 2, 2));

    // PieceFactory loop — factories in Java list2 order; first canGenerate
    // wins, then its generate() marks `used` flags.
    for (Setting* s : list) {
        if (s->used || s->aboveLevelThree()) continue;
        PieceKind kind;
        Setting* target = s;
        // DoubleXYRoomFactory
        if (s->presence[kEast] && !s->neighbors[kEast]->used &&
            s->presence[kUp] && !s->neighbors[kUp]->used &&
            s->neighbors[kEast]->presence[kUp] &&
            !s->neighbors[kEast]->neighbors[kUp]->used) {
            s->used = s->neighbors[kEast]->used = s->neighbors[kUp]->used =
                s->neighbors[kEast]->neighbors[kUp]->used = true;
            kind = PieceKind::DoubleXY;
        // DoubleYZRoomFactory
        } else if (s->presence[kNorth] && !s->neighbors[kNorth]->used &&
                   s->presence[kUp] && !s->neighbors[kUp]->used &&
                   s->neighbors[kNorth]->presence[kUp] &&
                   !s->neighbors[kNorth]->neighbors[kUp]->used) {
            s->used = s->neighbors[kNorth]->used = s->neighbors[kUp]->used =
                s->neighbors[kNorth]->neighbors[kUp]->used = true;
            kind = PieceKind::DoubleYZ;
        // DoubleZRoomFactory
        } else if (s->presence[kNorth] && !s->neighbors[kNorth]->used) {
            Setting* ps = s;
            if (!s->presence[kNorth] || s->neighbors[kNorth]->used)
                ps = s->neighbors[kSouth];
            if (!ps) continue;
            ps->used = true;
            if (ps->neighbors[kNorth]) ps->neighbors[kNorth]->used = true;
            target = ps;
            kind = PieceKind::DoubleZ;
        // DoubleXRoomFactory
        } else if (s->presence[kEast] && !s->neighbors[kEast]->used) {
            s->used = true;
            s->neighbors[kEast]->used = true;
            kind = PieceKind::DoubleX;
        // DoubleYRoomFactory
        } else if (s->presence[kUp] && !s->neighbors[kUp]->used) {
            s->used = true;
            s->neighbors[kUp]->used = true;
            kind = PieceKind::DoubleY;
        // SimpleRoomTopFactory
        } else if (!s->presence[kWest] && !s->presence[kEast] &&
                   !s->presence[kNorth] && !s->presence[kSouth] &&
                   !s->presence[kUp]) {
            s->used = true;
            kind = PieceKind::SimpleTop;
        // SimpleRoomFactory — always succeeds
        } else {
            s->used = true;
            kind = PieceKind::Simple;
        }
        const int si = static_cast<int>(kind);
        const int simpleKind =
            (kind == PieceKind::Simple) ? rng.nextInt(3) : 0;
        pieces.push_back(makeRoomPiece(*this, kind, dir, target,
                                       kRoomSizes[si][0], kRoomSizes[si][1],
                                       kRoomSizes[si][2], simpleKind));
    }

    // Offset every piece box into world space (Base ctor tail).
    const int ly = base.box.minY;
    const int lx = baseTx(9, 22);
    const int lz = baseTz(9, 22);
    for (auto& p : pieces) p.box.offset(lx, ly, lz);

    // Wing rooms + penthouse — boxes via BlockBox.create (normalized).
    int n = rng.nextInt();
    {
        Piece p;
        p.kind = PieceKind::WingRoom;
        p.facing = dir;
        p.wingKind = n++ & 1;
        p.g = this;
        p.box = Box::create(baseTx(1, 1), base.ty(1), baseTz(1, 1),
                            baseTx(23, 21), base.ty(8), baseTz(23, 21));
        pieces.push_back(p);
    }
    {
        Piece p;
        p.kind = PieceKind::WingRoom;
        p.facing = dir;
        p.wingKind = n++ & 1;
        p.g = this;
        p.box = Box::create(baseTx(34, 1), base.ty(1), baseTz(34, 1),
                            baseTx(56, 21), base.ty(8), baseTz(56, 21));
        pieces.push_back(p);
    }
    {
        Piece p;
        p.kind = PieceKind::Penthouse;
        p.facing = dir;
        p.g = this;
        p.box = Box::create(baseTx(22, 22), base.ty(13), baseTz(22, 22),
                            baseTx(35, 35), base.ty(17), baseTz(35, 35));
        pieces.push_back(p);
    }
}

// ---------------------------------------------------------------------
// Base.generate — Java Base.generate
// ---------------------------------------------------------------------

void Piece::genBase() {
    const int i = std::max(63, 64) - box.minY;  // max(seaLevel,64)-minY = 25
    setAirAndWater(0, 0, 0, 58, i, 58);
    towerSection(false, 0);
    towerSection(true, 33);
    gallerySection();
    facadeSection();
    rotundaSection();
    cloisterSection();
    promenadeSection();
    sanctumSection();
    for (int j = 0; j < 7; ++j) {
        int k = 0;
        while (k < 7) {
            if (k == 0 && j == 3) k = 6;
            const int l = j * 9;
            const int m = k * 9;
            for (int n = 0; n < 4; ++n) {
                for (int o = 0; o < 4; ++o) {
                    addBlock(l + n, 0, m + o, g->prismarineBricks);
                    fillDown(l + n, -1, m + o, g->prismarineBricks);
                }
            }
            if (j == 0 || j == 6) ++k;
            else k += 6;
        }
    }
    for (int j = 0; j < 5; ++j) {
        setAirAndWater(-1 - j, 0 + j * 2, -1 - j, -1 - j, 23, 58 + j);
        setAirAndWater(58 + j, 0 + j * 2, -1 - j, 58 + j, 23, 58 + j);
        setAirAndWater(0 - j, 0 + j * 2, -1 - j, 57 + j, 23, -1 - j);
        setAirAndWater(0 - j, 0 + j * 2, 58 + j, 57 + j, 23, 58 + j);
    }
    for (auto& p : g->pieces)
        if (p.box.intersects(g->clip)) p.gen();
}

// ---------------------------------------------------------------------
// Structure entry — OceanMonumentFeature.shouldStartAt + Start
// ---------------------------------------------------------------------

namespace {

constexpr std::int64_t kMonumentSalt = 0x51A7E5;

// Java getBiomesInArea samples the biome source on a 4-block (quart) grid.
bool areaPredicate(const StructureContext& context, int wx, int wz, int radius,
                   const std::function<bool(const gen::BiomeDefinition&)>& pred) {
    auto floor4 = [](int v) { return v >= 0 ? v / 4 : -((-v + 3) / 4); };
    for (int qx = floor4(wx - radius); qx <= floor4(wx + radius); ++qx)
        for (int qz = floor4(wz - radius); qz <= floor4(wz + radius); ++qz)
            if (!pred(context.biomeAt(qx * 4 + 2, qz * 4 + 2))) return false;
    return true;
}

bool hasMonumentFeature(const gen::BiomeDefinition& b) {
    return b.name.find("ocean") != std::string::npos;
}
bool isOceanOrRiver(const gen::BiomeDefinition& b) {
    return b.name.find("ocean") != std::string::npos || b.name == "river";
}

} // namespace

void Piece::genPenthouse() {

            int i;
            fillOutline(2, -1, 2, 11, -1, 11, g->prismarineBricks, g->prismarineBricks);
            fillOutline(0, -1, 0, 1, -1, 11, g->prismarine, g->prismarine);
            fillOutline(12, -1, 0, 13, -1, 11, g->prismarine, g->prismarine);
            fillOutline(2, -1, 0, 11, -1, 1, g->prismarine, g->prismarine);
            fillOutline(2, -1, 12, 11, -1, 13, g->prismarine, g->prismarine);
            fillOutline(0, 0, 0, 0, 0, 13, g->prismarineBricks, g->prismarineBricks);
            fillOutline(13, 0, 0, 13, 0, 13, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 0, 0, 12, 0, 0, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 0, 13, 12, 0, 13, g->prismarineBricks, g->prismarineBricks);
            for (i = 2; i <= 11; i += 3) {
                addBlock(0, 0, i, g->seaLantern);
                addBlock(13, 0, i, g->seaLantern);
                addBlock(i, 0, 0, g->seaLantern);
            }
            fillOutline(2, 0, 3, 4, 0, 9, g->prismarineBricks, g->prismarineBricks);
            fillOutline(9, 0, 3, 11, 0, 9, g->prismarineBricks, g->prismarineBricks);
            fillOutline(4, 0, 9, 9, 0, 11, g->prismarineBricks, g->prismarineBricks);
            addBlock(5, 0, 8, g->prismarineBricks);
            addBlock(8, 0, 8, g->prismarineBricks);
            addBlock(10, 0, 10, g->prismarineBricks);
            addBlock(3, 0, 10, g->prismarineBricks);
            fillOutline(3, 0, 3, 3, 0, 7, g->darkPrismarine, g->darkPrismarine);
            fillOutline(10, 0, 3, 10, 0, 7, g->darkPrismarine, g->darkPrismarine);
            fillOutline(6, 0, 10, 7, 0, 10, g->darkPrismarine, g->darkPrismarine);
            i = 3;
            for (int j = 0; j < 2; ++j) {
                for (int k = 2; k <= 8; k += 3) {
                    fillOutline(i, 0, k, i, 2, k, g->prismarineBricks, g->prismarineBricks);
                }
                i = 10;
            }
            fillOutline(5, 0, 10, 5, 2, 10, g->prismarineBricks, g->prismarineBricks);
            fillOutline(8, 0, 10, 8, 2, 10, g->prismarineBricks, g->prismarineBricks);
            fillOutline(6, -1, 7, 7, -1, 8, g->darkPrismarine, g->darkPrismarine);
            setAirAndWater(6, -1, 3, 7, -1, 4);
            // elder guardian spawn (entity spawn unsupported)
            
        
}

void Piece::genWing() {

            if (wingKind == 0) {
                int i;
                for (i = 0; i < 4; ++i) {
                    fillOutline(10 - i, 3 - i, 20 - i, 12 + i, 3 - i, 20, g->prismarineBricks, g->prismarineBricks);
                }
                fillOutline(7, 0, 6, 15, 0, 16, g->prismarineBricks, g->prismarineBricks);
                fillOutline(6, 0, 6, 6, 3, 20, g->prismarineBricks, g->prismarineBricks);
                fillOutline(16, 0, 6, 16, 3, 20, g->prismarineBricks, g->prismarineBricks);
                fillOutline(7, 1, 7, 7, 1, 20, g->prismarineBricks, g->prismarineBricks);
                fillOutline(15, 1, 7, 15, 1, 20, g->prismarineBricks, g->prismarineBricks);
                fillOutline(7, 1, 6, 9, 3, 6, g->prismarineBricks, g->prismarineBricks);
                fillOutline(13, 1, 6, 15, 3, 6, g->prismarineBricks, g->prismarineBricks);
                fillOutline(8, 1, 7, 9, 1, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(13, 1, 7, 14, 1, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(9, 0, 5, 13, 0, 5, g->prismarineBricks, g->prismarineBricks);
                fillOutline(10, 0, 7, 12, 0, 7, g->darkPrismarine, g->darkPrismarine);
                fillOutline(8, 0, 10, 8, 0, 12, g->darkPrismarine, g->darkPrismarine);
                fillOutline(14, 0, 10, 14, 0, 12, g->darkPrismarine, g->darkPrismarine);
                for (i = 18; i >= 7; i -= 3) {
                    addBlock(6, 3, i, g->seaLantern);
                    addBlock(16, 3, i, g->seaLantern);
                }
                addBlock(10, 0, 10, g->seaLantern);
                addBlock(12, 0, 10, g->seaLantern);
                addBlock(10, 0, 12, g->seaLantern);
                addBlock(12, 0, 12, g->seaLantern);
                addBlock(8, 3, 6, g->seaLantern);
                addBlock(14, 3, 6, g->seaLantern);
                addBlock(4, 2, 4, g->prismarineBricks);
                addBlock(4, 1, 4, g->seaLantern);
                addBlock(4, 0, 4, g->prismarineBricks);
                addBlock(18, 2, 4, g->prismarineBricks);
                addBlock(18, 1, 4, g->seaLantern);
                addBlock(18, 0, 4, g->prismarineBricks);
                addBlock(4, 2, 18, g->prismarineBricks);
                addBlock(4, 1, 18, g->seaLantern);
                addBlock(4, 0, 18, g->prismarineBricks);
                addBlock(18, 2, 18, g->prismarineBricks);
                addBlock(18, 1, 18, g->seaLantern);
                addBlock(18, 0, 18, g->prismarineBricks);
                addBlock(9, 7, 20, g->prismarineBricks);
                addBlock(13, 7, 20, g->prismarineBricks);
                fillOutline(6, 0, 21, 7, 4, 21, g->prismarineBricks, g->prismarineBricks);
                fillOutline(15, 0, 21, 16, 4, 21, g->prismarineBricks, g->prismarineBricks);
                // elder guardian spawn (entity spawn unsupported)
            } else if (wingKind == 1) {
                int l;
                fillOutline(9, 3, 18, 13, 3, 20, g->prismarineBricks, g->prismarineBricks);
                fillOutline(9, 0, 18, 9, 2, 18, g->prismarineBricks, g->prismarineBricks);
                fillOutline(13, 0, 18, 13, 2, 18, g->prismarineBricks, g->prismarineBricks);
                int i = 9;
                int j = 20;
                int k = 5;
                for (l = 0; l < 2; ++l) {
                    addBlock(i, 6, 20, g->prismarineBricks);
                    addBlock(i, 5, 20, g->seaLantern);
                    addBlock(i, 4, 20, g->prismarineBricks);
                    i = 13;
                }
                fillOutline(7, 3, 7, 15, 3, 14, g->prismarineBricks, g->prismarineBricks);
                i = 10;
                for (l = 0; l < 2; ++l) {
                    fillOutline(i, 0, 10, i, 6, 10, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(i, 0, 12, i, 6, 12, g->prismarineBricks, g->prismarineBricks);
                    addBlock(i, 0, 10, g->seaLantern);
                    addBlock(i, 0, 12, g->seaLantern);
                    addBlock(i, 4, 10, g->seaLantern);
                    addBlock(i, 4, 12, g->seaLantern);
                    i = 12;
                }
                i = 8;
                for (l = 0; l < 2; ++l) {
                    fillOutline(i, 0, 7, i, 2, 7, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(i, 0, 14, i, 2, 14, g->prismarineBricks, g->prismarineBricks);
                    i = 14;
                }
                fillOutline(8, 3, 8, 8, 3, 13, g->darkPrismarine, g->darkPrismarine);
                fillOutline(14, 3, 8, 14, 3, 13, g->darkPrismarine, g->darkPrismarine);
                // elder guardian spawn (entity spawn unsupported)
            }
            
        
}

void Piece::genCore() {

            fillWaterOnly(1, 8, 0, 14, 8, 14, g->prismarine);
            int i = 7;
            std::uint16_t blockState = g->prismarineBricks;
            fillOutline(0, 7, 0, 0, 7, 15, blockState, blockState);
            fillOutline(15, 7, 0, 15, 7, 15, blockState, blockState);
            fillOutline(1, 7, 0, 15, 7, 0, blockState, blockState);
            fillOutline(1, 7, 15, 14, 7, 15, blockState, blockState);
            for (i = 1; i <= 6; ++i) {
                blockState = g->prismarineBricks;
                if (i == 2 || i == 6) {
                    blockState = g->prismarine;
                }
                for (int j = 0; j <= 15; j += 15) {
                    fillOutline(j, i, 0, j, i, 1, blockState, blockState);
                    fillOutline(j, i, 6, j, i, 9, blockState, blockState);
                    fillOutline(j, i, 14, j, i, 15, blockState, blockState);
                }
                fillOutline(1, i, 0, 1, i, 0, blockState, blockState);
                fillOutline(6, i, 0, 9, i, 0, blockState, blockState);
                fillOutline(14, i, 0, 14, i, 0, blockState, blockState);
                fillOutline(1, i, 15, 14, i, 15, blockState, blockState);
            }
            fillOutline(6, 3, 6, 9, 6, 9, g->darkPrismarine, g->darkPrismarine);
            fillOutline(7, 4, 7, 8, 5, 8, g->goldBlock, g->goldBlock);
            for (i = 3; i <= 6; i += 3) {
                for (int k = 6; k <= 9; k += 3) {
                    addBlock(k, i, 6, g->seaLantern);
                    addBlock(k, i, 9, g->seaLantern);
                }
            }
            fillOutline(5, 1, 6, 5, 2, 6, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 1, 9, 5, 2, 9, g->prismarineBricks, g->prismarineBricks);
            fillOutline(10, 1, 6, 10, 2, 6, g->prismarineBricks, g->prismarineBricks);
            fillOutline(10, 1, 9, 10, 2, 9, g->prismarineBricks, g->prismarineBricks);
            fillOutline(6, 1, 5, 6, 2, 5, g->prismarineBricks, g->prismarineBricks);
            fillOutline(9, 1, 5, 9, 2, 5, g->prismarineBricks, g->prismarineBricks);
            fillOutline(6, 1, 10, 6, 2, 10, g->prismarineBricks, g->prismarineBricks);
            fillOutline(9, 1, 10, 9, 2, 10, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 2, 5, 5, 6, 5, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 2, 10, 5, 6, 10, g->prismarineBricks, g->prismarineBricks);
            fillOutline(10, 2, 5, 10, 6, 5, g->prismarineBricks, g->prismarineBricks);
            fillOutline(10, 2, 10, 10, 6, 10, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 7, 1, 5, 7, 6, g->prismarineBricks, g->prismarineBricks);
            fillOutline(10, 7, 1, 10, 7, 6, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 7, 9, 5, 7, 14, g->prismarineBricks, g->prismarineBricks);
            fillOutline(10, 7, 9, 10, 7, 14, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 7, 5, 6, 7, 5, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 7, 10, 6, 7, 10, g->prismarineBricks, g->prismarineBricks);
            fillOutline(9, 7, 5, 14, 7, 5, g->prismarineBricks, g->prismarineBricks);
            fillOutline(9, 7, 10, 14, 7, 10, g->prismarineBricks, g->prismarineBricks);
            fillOutline(2, 1, 2, 2, 1, 3, g->prismarineBricks, g->prismarineBricks);
            fillOutline(3, 1, 2, 3, 1, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(13, 1, 2, 13, 1, 3, g->prismarineBricks, g->prismarineBricks);
            fillOutline(12, 1, 2, 12, 1, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(2, 1, 12, 2, 1, 13, g->prismarineBricks, g->prismarineBricks);
            fillOutline(3, 1, 13, 3, 1, 13, g->prismarineBricks, g->prismarineBricks);
            fillOutline(13, 1, 12, 13, 1, 13, g->prismarineBricks, g->prismarineBricks);
            fillOutline(12, 1, 13, 12, 1, 13, g->prismarineBricks, g->prismarineBricks);
            
        
}

void Piece::genDoubleYZ() {

            std::uint16_t blockState;
            int i;
            Setting* pieceSetting = setting->neighbors[kNorth];
            Setting* pieceSetting2 = setting;
            Setting* pieceSetting3 = pieceSetting->neighbors[kUp];
            Setting* pieceSetting4 = pieceSetting2->neighbors[kUp];
            if (setting->roomIndex / 25 > 0) {
                floorPattern(0, 8, pieceSetting->presence[kDown]);
                floorPattern(0, 0, pieceSetting2->presence[kDown]);
            }
            if (pieceSetting4->neighbors[kUp] == nullptr) {
                fillWaterOnly(1, 8, 1, 6, 8, 7, g->prismarine);
            }
            if (pieceSetting3->neighbors[kUp] == nullptr) {
                fillWaterOnly(1, 8, 8, 6, 8, 14, g->prismarine);
            }
            for (i = 1; i <= 7; ++i) {
                blockState = g->prismarineBricks;
                if (i == 2 || i == 6) {
                    blockState = g->prismarine;
                }
                fillOutline(0, i, 0, 0, i, 15, blockState, blockState);
                fillOutline(7, i, 0, 7, i, 15, blockState, blockState);
                fillOutline(1, i, 0, 6, i, 0, blockState, blockState);
                fillOutline(1, i, 15, 6, i, 15, blockState, blockState);
            }
            for (i = 1; i <= 7; ++i) {
                blockState = g->darkPrismarine;
                if (i == 2 || i == 6) {
                    blockState = g->seaLantern;
                }
                fillOutline(3, i, 7, 4, i, 8, blockState, blockState);
            }
            if (pieceSetting2->presence[kSouth]) {
                setAirAndWater(3, 1, 0, 4, 2, 0);
            }
            if (pieceSetting2->presence[kEast]) {
                setAirAndWater(7, 1, 3, 7, 2, 4);
            }
            if (pieceSetting2->presence[kWest]) {
                setAirAndWater(0, 1, 3, 0, 2, 4);
            }
            if (pieceSetting->presence[kNorth]) {
                setAirAndWater(3, 1, 15, 4, 2, 15);
            }
            if (pieceSetting->presence[kWest]) {
                setAirAndWater(0, 1, 11, 0, 2, 12);
            }
            if (pieceSetting->presence[kEast]) {
                setAirAndWater(7, 1, 11, 7, 2, 12);
            }
            if (pieceSetting4->presence[kSouth]) {
                setAirAndWater(3, 5, 0, 4, 6, 0);
            }
            if (pieceSetting4->presence[kEast]) {
                setAirAndWater(7, 5, 3, 7, 6, 4);
                fillOutline(5, 4, 2, 6, 4, 5, g->prismarineBricks, g->prismarineBricks);
                fillOutline(6, 1, 2, 6, 3, 2, g->prismarineBricks, g->prismarineBricks);
                fillOutline(6, 1, 5, 6, 3, 5, g->prismarineBricks, g->prismarineBricks);
            }
            if (pieceSetting4->presence[kWest]) {
                setAirAndWater(0, 5, 3, 0, 6, 4);
                fillOutline(1, 4, 2, 2, 4, 5, g->prismarineBricks, g->prismarineBricks);
                fillOutline(1, 1, 2, 1, 3, 2, g->prismarineBricks, g->prismarineBricks);
                fillOutline(1, 1, 5, 1, 3, 5, g->prismarineBricks, g->prismarineBricks);
            }
            if (pieceSetting3->presence[kNorth]) {
                setAirAndWater(3, 5, 15, 4, 6, 15);
            }
            if (pieceSetting3->presence[kWest]) {
                setAirAndWater(0, 5, 11, 0, 6, 12);
                fillOutline(1, 4, 10, 2, 4, 13, g->prismarineBricks, g->prismarineBricks);
                fillOutline(1, 1, 10, 1, 3, 10, g->prismarineBricks, g->prismarineBricks);
                fillOutline(1, 1, 13, 1, 3, 13, g->prismarineBricks, g->prismarineBricks);
            }
            if (pieceSetting3->presence[kEast]) {
                setAirAndWater(7, 5, 11, 7, 6, 12);
                fillOutline(5, 4, 10, 6, 4, 13, g->prismarineBricks, g->prismarineBricks);
                fillOutline(6, 1, 10, 6, 3, 10, g->prismarineBricks, g->prismarineBricks);
                fillOutline(6, 1, 13, 6, 3, 13, g->prismarineBricks, g->prismarineBricks);
            }
            
        
}

void Piece::genDoubleXY() {

            Setting* pieceSetting = setting->neighbors[kEast];
            Setting* pieceSetting2 = setting;
            Setting* pieceSetting3 = pieceSetting2->neighbors[kUp];
            Setting* pieceSetting4 = pieceSetting->neighbors[kUp];
            if (setting->roomIndex / 25 > 0) {
                floorPattern(8, 0, pieceSetting->presence[kDown]);
                floorPattern(0, 0, pieceSetting2->presence[kDown]);
            }
            if (pieceSetting3->neighbors[kUp] == nullptr) {
                fillWaterOnly(1, 8, 1, 7, 8, 6, g->prismarine);
            }
            if (pieceSetting4->neighbors[kUp] == nullptr) {
                fillWaterOnly(8, 8, 1, 14, 8, 6, g->prismarine);
            }
            for (int i = 1; i <= 7; ++i) {
                std::uint16_t blockState = g->prismarineBricks;
                if (i == 2 || i == 6) {
                    blockState = g->prismarine;
                }
                fillOutline(0, i, 0, 0, i, 7, blockState, blockState);
                fillOutline(15, i, 0, 15, i, 7, blockState, blockState);
                fillOutline(1, i, 0, 15, i, 0, blockState, blockState);
                fillOutline(1, i, 7, 14, i, 7, blockState, blockState);
            }
            fillOutline(2, 1, 3, 2, 7, 4, g->prismarineBricks, g->prismarineBricks);
            fillOutline(3, 1, 2, 4, 7, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(3, 1, 5, 4, 7, 5, g->prismarineBricks, g->prismarineBricks);
            fillOutline(13, 1, 3, 13, 7, 4, g->prismarineBricks, g->prismarineBricks);
            fillOutline(11, 1, 2, 12, 7, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(11, 1, 5, 12, 7, 5, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 1, 3, 5, 3, 4, g->prismarineBricks, g->prismarineBricks);
            fillOutline(10, 1, 3, 10, 3, 4, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 7, 2, 10, 7, 5, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 5, 2, 5, 7, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(10, 5, 2, 10, 7, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 5, 5, 5, 7, 5, g->prismarineBricks, g->prismarineBricks);
            fillOutline(10, 5, 5, 10, 7, 5, g->prismarineBricks, g->prismarineBricks);
            addBlock(6, 6, 2, g->prismarineBricks);
            addBlock(9, 6, 2, g->prismarineBricks);
            addBlock(6, 6, 5, g->prismarineBricks);
            addBlock(9, 6, 5, g->prismarineBricks);
            fillOutline(5, 4, 3, 6, 4, 4, g->prismarineBricks, g->prismarineBricks);
            fillOutline(9, 4, 3, 10, 4, 4, g->prismarineBricks, g->prismarineBricks);
            addBlock(5, 4, 2, g->seaLantern);
            addBlock(5, 4, 5, g->seaLantern);
            addBlock(10, 4, 2, g->seaLantern);
            addBlock(10, 4, 5, g->seaLantern);
            if (pieceSetting2->presence[kSouth]) {
                setAirAndWater(3, 1, 0, 4, 2, 0);
            }
            if (pieceSetting2->presence[kNorth]) {
                setAirAndWater(3, 1, 7, 4, 2, 7);
            }
            if (pieceSetting2->presence[kWest]) {
                setAirAndWater(0, 1, 3, 0, 2, 4);
            }
            if (pieceSetting->presence[kSouth]) {
                setAirAndWater(11, 1, 0, 12, 2, 0);
            }
            if (pieceSetting->presence[kNorth]) {
                setAirAndWater(11, 1, 7, 12, 2, 7);
            }
            if (pieceSetting->presence[kEast]) {
                setAirAndWater(15, 1, 3, 15, 2, 4);
            }
            if (pieceSetting3->presence[kSouth]) {
                setAirAndWater(3, 5, 0, 4, 6, 0);
            }
            if (pieceSetting3->presence[kNorth]) {
                setAirAndWater(3, 5, 7, 4, 6, 7);
            }
            if (pieceSetting3->presence[kWest]) {
                setAirAndWater(0, 5, 3, 0, 6, 4);
            }
            if (pieceSetting4->presence[kSouth]) {
                setAirAndWater(11, 5, 0, 12, 6, 0);
            }
            if (pieceSetting4->presence[kNorth]) {
                setAirAndWater(11, 5, 7, 12, 6, 7);
            }
            if (pieceSetting4->presence[kEast]) {
                setAirAndWater(15, 5, 3, 15, 6, 4);
            }
            
        
}

void Piece::genDoubleZ() {

            Setting* pieceSetting = setting->neighbors[kNorth];
            Setting* pieceSetting2 = setting;
            if (setting->roomIndex / 25 > 0) {
                floorPattern(0, 8, pieceSetting->presence[kDown]);
                floorPattern(0, 0, pieceSetting2->presence[kDown]);
            }
            if (pieceSetting2->neighbors[kUp] == nullptr) {
                fillWaterOnly(1, 4, 1, 6, 4, 7, g->prismarine);
            }
            if (pieceSetting->neighbors[kUp] == nullptr) {
                fillWaterOnly(1, 4, 8, 6, 4, 14, g->prismarine);
            }
            fillOutline(0, 3, 0, 0, 3, 15, g->prismarineBricks, g->prismarineBricks);
            fillOutline(7, 3, 0, 7, 3, 15, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 3, 0, 7, 3, 0, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 3, 15, 6, 3, 15, g->prismarineBricks, g->prismarineBricks);
            fillOutline(0, 2, 0, 0, 2, 15, g->prismarine, g->prismarine);
            fillOutline(7, 2, 0, 7, 2, 15, g->prismarine, g->prismarine);
            fillOutline(1, 2, 0, 7, 2, 0, g->prismarine, g->prismarine);
            fillOutline(1, 2, 15, 6, 2, 15, g->prismarine, g->prismarine);
            fillOutline(0, 1, 0, 0, 1, 15, g->prismarineBricks, g->prismarineBricks);
            fillOutline(7, 1, 0, 7, 1, 15, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 1, 0, 7, 1, 0, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 1, 15, 6, 1, 15, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 1, 1, 1, 1, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(6, 1, 1, 6, 1, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 3, 1, 1, 3, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(6, 3, 1, 6, 3, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 1, 13, 1, 1, 14, g->prismarineBricks, g->prismarineBricks);
            fillOutline(6, 1, 13, 6, 1, 14, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 3, 13, 1, 3, 14, g->prismarineBricks, g->prismarineBricks);
            fillOutline(6, 3, 13, 6, 3, 14, g->prismarineBricks, g->prismarineBricks);
            fillOutline(2, 1, 6, 2, 3, 6, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 1, 6, 5, 3, 6, g->prismarineBricks, g->prismarineBricks);
            fillOutline(2, 1, 9, 2, 3, 9, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 1, 9, 5, 3, 9, g->prismarineBricks, g->prismarineBricks);
            fillOutline(3, 2, 6, 4, 2, 6, g->prismarineBricks, g->prismarineBricks);
            fillOutline(3, 2, 9, 4, 2, 9, g->prismarineBricks, g->prismarineBricks);
            fillOutline(2, 2, 7, 2, 2, 8, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 2, 7, 5, 2, 8, g->prismarineBricks, g->prismarineBricks);
            addBlock(2, 2, 5, g->seaLantern);
            addBlock(5, 2, 5, g->seaLantern);
            addBlock(2, 2, 10, g->seaLantern);
            addBlock(5, 2, 10, g->seaLantern);
            addBlock(2, 3, 5, g->prismarineBricks);
            addBlock(5, 3, 5, g->prismarineBricks);
            addBlock(2, 3, 10, g->prismarineBricks);
            addBlock(5, 3, 10, g->prismarineBricks);
            if (pieceSetting2->presence[kSouth]) {
                setAirAndWater(3, 1, 0, 4, 2, 0);
            }
            if (pieceSetting2->presence[kEast]) {
                setAirAndWater(7, 1, 3, 7, 2, 4);
            }
            if (pieceSetting2->presence[kWest]) {
                setAirAndWater(0, 1, 3, 0, 2, 4);
            }
            if (pieceSetting->presence[kNorth]) {
                setAirAndWater(3, 1, 15, 4, 2, 15);
            }
            if (pieceSetting->presence[kWest]) {
                setAirAndWater(0, 1, 11, 0, 2, 12);
            }
            if (pieceSetting->presence[kEast]) {
                setAirAndWater(7, 1, 11, 7, 2, 12);
            }
            
        
}

void Piece::genDoubleX() {

            Setting* pieceSetting = setting->neighbors[kEast];
            Setting* pieceSetting2 = setting;
            if (setting->roomIndex / 25 > 0) {
                floorPattern(8, 0, pieceSetting->presence[kDown]);
                floorPattern(0, 0, pieceSetting2->presence[kDown]);
            }
            if (pieceSetting2->neighbors[kUp] == nullptr) {
                fillWaterOnly(1, 4, 1, 7, 4, 6, g->prismarine);
            }
            if (pieceSetting->neighbors[kUp] == nullptr) {
                fillWaterOnly(8, 4, 1, 14, 4, 6, g->prismarine);
            }
            fillOutline(0, 3, 0, 0, 3, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(15, 3, 0, 15, 3, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 3, 0, 15, 3, 0, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 3, 7, 14, 3, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(0, 2, 0, 0, 2, 7, g->prismarine, g->prismarine);
            fillOutline(15, 2, 0, 15, 2, 7, g->prismarine, g->prismarine);
            fillOutline(1, 2, 0, 15, 2, 0, g->prismarine, g->prismarine);
            fillOutline(1, 2, 7, 14, 2, 7, g->prismarine, g->prismarine);
            fillOutline(0, 1, 0, 0, 1, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(15, 1, 0, 15, 1, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 1, 0, 15, 1, 0, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 1, 7, 14, 1, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 1, 0, 10, 1, 4, g->prismarineBricks, g->prismarineBricks);
            fillOutline(6, 2, 0, 9, 2, 3, g->prismarine, g->prismarine);
            fillOutline(5, 3, 0, 10, 3, 4, g->prismarineBricks, g->prismarineBricks);
            addBlock(6, 2, 3, g->seaLantern);
            addBlock(9, 2, 3, g->seaLantern);
            if (pieceSetting2->presence[kSouth]) {
                setAirAndWater(3, 1, 0, 4, 2, 0);
            }
            if (pieceSetting2->presence[kNorth]) {
                setAirAndWater(3, 1, 7, 4, 2, 7);
            }
            if (pieceSetting2->presence[kWest]) {
                setAirAndWater(0, 1, 3, 0, 2, 4);
            }
            if (pieceSetting->presence[kSouth]) {
                setAirAndWater(11, 1, 0, 12, 2, 0);
            }
            if (pieceSetting->presence[kNorth]) {
                setAirAndWater(11, 1, 7, 12, 2, 7);
            }
            if (pieceSetting->presence[kEast]) {
                setAirAndWater(15, 1, 3, 15, 2, 4);
            }
            
        
}

void Piece::genDoubleY() {

            Setting* pieceSetting;
            if (setting->roomIndex / 25 > 0) {
                floorPattern(0, 0, setting->presence[kDown]);
            }
            if ((pieceSetting = setting->neighbors[kUp])->neighbors[kUp] == nullptr) {
                fillWaterOnly(1, 8, 1, 6, 8, 6, g->prismarine);
            }
            fillOutline(0, 4, 0, 0, 4, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(7, 4, 0, 7, 4, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 4, 0, 6, 4, 0, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 4, 7, 6, 4, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(2, 4, 1, 2, 4, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 4, 2, 1, 4, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 4, 1, 5, 4, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(6, 4, 2, 6, 4, 2, g->prismarineBricks, g->prismarineBricks);
            fillOutline(2, 4, 5, 2, 4, 6, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 4, 5, 1, 4, 5, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 4, 5, 5, 4, 6, g->prismarineBricks, g->prismarineBricks);
            fillOutline(6, 4, 5, 6, 4, 5, g->prismarineBricks, g->prismarineBricks);
            Setting* pieceSetting2 = setting;
            for (int i = 1; i <= 5; i += 4) {
                int j = 0;
                if (pieceSetting2->presence[kSouth]) {
                    fillOutline(2, i, j, 2, i + 2, j, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(5, i, j, 5, i + 2, j, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(3, i + 2, j, 4, i + 2, j, g->prismarineBricks, g->prismarineBricks);
                } else {
                    fillOutline(0, i, j, 7, i + 2, j, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(0, i + 1, j, 7, i + 1, j, g->prismarine, g->prismarine);
                }
                j = 7;
                if (pieceSetting2->presence[kNorth]) {
                    fillOutline(2, i, j, 2, i + 2, j, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(5, i, j, 5, i + 2, j, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(3, i + 2, j, 4, i + 2, j, g->prismarineBricks, g->prismarineBricks);
                } else {
                    fillOutline(0, i, j, 7, i + 2, j, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(0, i + 1, j, 7, i + 1, j, g->prismarine, g->prismarine);
                }
                int k = 0;
                if (pieceSetting2->presence[kWest]) {
                    fillOutline(k, i, 2, k, i + 2, 2, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(k, i, 5, k, i + 2, 5, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(k, i + 2, 3, k, i + 2, 4, g->prismarineBricks, g->prismarineBricks);
                } else {
                    fillOutline(k, i, 0, k, i + 2, 7, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(k, i + 1, 0, k, i + 1, 7, g->prismarine, g->prismarine);
                }
                k = 7;
                if (pieceSetting2->presence[kEast]) {
                    fillOutline(k, i, 2, k, i + 2, 2, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(k, i, 5, k, i + 2, 5, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(k, i + 2, 3, k, i + 2, 4, g->prismarineBricks, g->prismarineBricks);
                } else {
                    fillOutline(k, i, 0, k, i + 2, 7, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(k, i + 1, 0, k, i + 1, 7, g->prismarine, g->prismarine);
                }
                pieceSetting2 = pieceSetting;
            }
            
        
}

void Piece::genSimpleTop() {

            if (setting->roomIndex / 25 > 0) {
                floorPattern(0, 0, setting->presence[kDown]);
            }
            if (setting->neighbors[kUp] == nullptr) {
                fillWaterOnly(1, 4, 1, 6, 4, 6, g->prismarine);
            }
            for (int i = 1; i <= 6; ++i) {
                for (int j = 1; j <= 6; ++j) {
                    if (g->rng.nextInt(3) == 0) continue;
                    int k = 2 + (g->rng.nextInt(4) == 0 ? 0 : 1);
                    std::uint16_t blockState = g->wetSponge;
                    fillOutline(i, k, j, i, 3, j, blockState, blockState);
                }
            }
            fillOutline(0, 1, 0, 0, 1, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(7, 1, 0, 7, 1, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 1, 0, 6, 1, 0, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 1, 7, 6, 1, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(0, 2, 0, 0, 2, 7, g->darkPrismarine, g->darkPrismarine);
            fillOutline(7, 2, 0, 7, 2, 7, g->darkPrismarine, g->darkPrismarine);
            fillOutline(1, 2, 0, 6, 2, 0, g->darkPrismarine, g->darkPrismarine);
            fillOutline(1, 2, 7, 6, 2, 7, g->darkPrismarine, g->darkPrismarine);
            fillOutline(0, 3, 0, 0, 3, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(7, 3, 0, 7, 3, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 3, 0, 6, 3, 0, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 3, 7, 6, 3, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(0, 1, 3, 0, 2, 4, g->darkPrismarine, g->darkPrismarine);
            fillOutline(7, 1, 3, 7, 2, 4, g->darkPrismarine, g->darkPrismarine);
            fillOutline(3, 1, 0, 4, 2, 0, g->darkPrismarine, g->darkPrismarine);
            fillOutline(3, 1, 7, 4, 2, 7, g->darkPrismarine, g->darkPrismarine);
            if (setting->presence[kSouth]) {
                setAirAndWater(3, 1, 0, 4, 2, 0);
            }
            
        
}

void Piece::genSimple() {

            bool bl;
            if (setting->roomIndex / 25 > 0) {
                floorPattern(0, 0, setting->presence[kDown]);
            }
            if (setting->neighbors[kUp] == nullptr) {
                fillWaterOnly(1, 4, 1, 6, 4, 6, g->prismarine);
            }
            bool bl2 = bl = simpleKind != 0 && g->rng.nextBoolean() && !setting->presence[kDown] && !setting->presence[kUp] && setting->countNeighbors() > 1;
            if (simpleKind == 0) {
                fillOutline(0, 1, 0, 2, 1, 2, g->prismarineBricks, g->prismarineBricks);
                fillOutline(0, 3, 0, 2, 3, 2, g->prismarineBricks, g->prismarineBricks);
                fillOutline(0, 2, 0, 0, 2, 2, g->prismarine, g->prismarine);
                fillOutline(1, 2, 0, 2, 2, 0, g->prismarine, g->prismarine);
                addBlock(1, 2, 1, g->seaLantern);
                fillOutline(5, 1, 0, 7, 1, 2, g->prismarineBricks, g->prismarineBricks);
                fillOutline(5, 3, 0, 7, 3, 2, g->prismarineBricks, g->prismarineBricks);
                fillOutline(7, 2, 0, 7, 2, 2, g->prismarine, g->prismarine);
                fillOutline(5, 2, 0, 6, 2, 0, g->prismarine, g->prismarine);
                addBlock(6, 2, 1, g->seaLantern);
                fillOutline(0, 1, 5, 2, 1, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(0, 3, 5, 2, 3, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(0, 2, 5, 0, 2, 7, g->prismarine, g->prismarine);
                fillOutline(1, 2, 7, 2, 2, 7, g->prismarine, g->prismarine);
                addBlock(1, 2, 6, g->seaLantern);
                fillOutline(5, 1, 5, 7, 1, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(5, 3, 5, 7, 3, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(7, 2, 5, 7, 2, 7, g->prismarine, g->prismarine);
                fillOutline(5, 2, 7, 6, 2, 7, g->prismarine, g->prismarine);
                addBlock(6, 2, 6, g->seaLantern);
                if (setting->presence[kSouth]) {
                    fillOutline(3, 3, 0, 4, 3, 0, g->prismarineBricks, g->prismarineBricks);
                } else {
                    fillOutline(3, 3, 0, 4, 3, 1, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(3, 2, 0, 4, 2, 0, g->prismarine, g->prismarine);
                    fillOutline(3, 1, 0, 4, 1, 1, g->prismarineBricks, g->prismarineBricks);
                }
                if (setting->presence[kNorth]) {
                    fillOutline(3, 3, 7, 4, 3, 7, g->prismarineBricks, g->prismarineBricks);
                } else {
                    fillOutline(3, 3, 6, 4, 3, 7, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(3, 2, 7, 4, 2, 7, g->prismarine, g->prismarine);
                    fillOutline(3, 1, 6, 4, 1, 7, g->prismarineBricks, g->prismarineBricks);
                }
                if (setting->presence[kWest]) {
                    fillOutline(0, 3, 3, 0, 3, 4, g->prismarineBricks, g->prismarineBricks);
                } else {
                    fillOutline(0, 3, 3, 1, 3, 4, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(0, 2, 3, 0, 2, 4, g->prismarine, g->prismarine);
                    fillOutline(0, 1, 3, 1, 1, 4, g->prismarineBricks, g->prismarineBricks);
                }
                if (setting->presence[kEast]) {
                    fillOutline(7, 3, 3, 7, 3, 4, g->prismarineBricks, g->prismarineBricks);
                } else {
                    fillOutline(6, 3, 3, 7, 3, 4, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(7, 2, 3, 7, 2, 4, g->prismarine, g->prismarine);
                    fillOutline(6, 1, 3, 7, 1, 4, g->prismarineBricks, g->prismarineBricks);
                }
            } else if (simpleKind == 1) {
                fillOutline(2, 1, 2, 2, 3, 2, g->prismarineBricks, g->prismarineBricks);
                fillOutline(2, 1, 5, 2, 3, 5, g->prismarineBricks, g->prismarineBricks);
                fillOutline(5, 1, 5, 5, 3, 5, g->prismarineBricks, g->prismarineBricks);
                fillOutline(5, 1, 2, 5, 3, 2, g->prismarineBricks, g->prismarineBricks);
                addBlock(2, 2, 2, g->seaLantern);
                addBlock(2, 2, 5, g->seaLantern);
                addBlock(5, 2, 5, g->seaLantern);
                addBlock(5, 2, 2, g->seaLantern);
                fillOutline(0, 1, 0, 1, 3, 0, g->prismarineBricks, g->prismarineBricks);
                fillOutline(0, 1, 1, 0, 3, 1, g->prismarineBricks, g->prismarineBricks);
                fillOutline(0, 1, 7, 1, 3, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(0, 1, 6, 0, 3, 6, g->prismarineBricks, g->prismarineBricks);
                fillOutline(6, 1, 7, 7, 3, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(7, 1, 6, 7, 3, 6, g->prismarineBricks, g->prismarineBricks);
                fillOutline(6, 1, 0, 7, 3, 0, g->prismarineBricks, g->prismarineBricks);
                fillOutline(7, 1, 1, 7, 3, 1, g->prismarineBricks, g->prismarineBricks);
                addBlock(1, 2, 0, g->prismarine);
                addBlock(0, 2, 1, g->prismarine);
                addBlock(1, 2, 7, g->prismarine);
                addBlock(0, 2, 6, g->prismarine);
                addBlock(6, 2, 7, g->prismarine);
                addBlock(7, 2, 6, g->prismarine);
                addBlock(6, 2, 0, g->prismarine);
                addBlock(7, 2, 1, g->prismarine);
                if (!setting->presence[kSouth]) {
                    fillOutline(1, 3, 0, 6, 3, 0, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(1, 2, 0, 6, 2, 0, g->prismarine, g->prismarine);
                    fillOutline(1, 1, 0, 6, 1, 0, g->prismarineBricks, g->prismarineBricks);
                }
                if (!setting->presence[kNorth]) {
                    fillOutline(1, 3, 7, 6, 3, 7, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(1, 2, 7, 6, 2, 7, g->prismarine, g->prismarine);
                    fillOutline(1, 1, 7, 6, 1, 7, g->prismarineBricks, g->prismarineBricks);
                }
                if (!setting->presence[kWest]) {
                    fillOutline(0, 3, 1, 0, 3, 6, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(0, 2, 1, 0, 2, 6, g->prismarine, g->prismarine);
                    fillOutline(0, 1, 1, 0, 1, 6, g->prismarineBricks, g->prismarineBricks);
                }
                if (!setting->presence[kEast]) {
                    fillOutline(7, 3, 1, 7, 3, 6, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(7, 2, 1, 7, 2, 6, g->prismarine, g->prismarine);
                    fillOutline(7, 1, 1, 7, 1, 6, g->prismarineBricks, g->prismarineBricks);
                }
            } else if (simpleKind == 2) {
                fillOutline(0, 1, 0, 0, 1, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(7, 1, 0, 7, 1, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(1, 1, 0, 6, 1, 0, g->prismarineBricks, g->prismarineBricks);
                fillOutline(1, 1, 7, 6, 1, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(0, 2, 0, 0, 2, 7, g->darkPrismarine, g->darkPrismarine);
                fillOutline(7, 2, 0, 7, 2, 7, g->darkPrismarine, g->darkPrismarine);
                fillOutline(1, 2, 0, 6, 2, 0, g->darkPrismarine, g->darkPrismarine);
                fillOutline(1, 2, 7, 6, 2, 7, g->darkPrismarine, g->darkPrismarine);
                fillOutline(0, 3, 0, 0, 3, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(7, 3, 0, 7, 3, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(1, 3, 0, 6, 3, 0, g->prismarineBricks, g->prismarineBricks);
                fillOutline(1, 3, 7, 6, 3, 7, g->prismarineBricks, g->prismarineBricks);
                fillOutline(0, 1, 3, 0, 2, 4, g->darkPrismarine, g->darkPrismarine);
                fillOutline(7, 1, 3, 7, 2, 4, g->darkPrismarine, g->darkPrismarine);
                fillOutline(3, 1, 0, 4, 2, 0, g->darkPrismarine, g->darkPrismarine);
                fillOutline(3, 1, 7, 4, 2, 7, g->darkPrismarine, g->darkPrismarine);
                if (setting->presence[kSouth]) {
                    setAirAndWater(3, 1, 0, 4, 2, 0);
                }
                if (setting->presence[kNorth]) {
                    setAirAndWater(3, 1, 7, 4, 2, 7);
                }
                if (setting->presence[kWest]) {
                    setAirAndWater(0, 1, 3, 0, 2, 4);
                }
                if (setting->presence[kEast]) {
                    setAirAndWater(7, 1, 3, 7, 2, 4);
                }
            }
            if (bl) {
                fillOutline(3, 1, 3, 4, 1, 4, g->prismarineBricks, g->prismarineBricks);
                fillOutline(3, 2, 3, 4, 2, 4, g->prismarine, g->prismarine);
                fillOutline(3, 3, 3, 4, 3, 4, g->prismarineBricks, g->prismarineBricks);
            }
            
        
}

void Piece::genEntry() {

            fillOutline(0, 3, 0, 2, 3, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 3, 0, 7, 3, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(0, 2, 0, 1, 2, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(6, 2, 0, 7, 2, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(0, 1, 0, 0, 1, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(7, 1, 0, 7, 1, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(0, 1, 7, 7, 3, 7, g->prismarineBricks, g->prismarineBricks);
            fillOutline(1, 1, 0, 2, 3, 0, g->prismarineBricks, g->prismarineBricks);
            fillOutline(5, 1, 0, 6, 3, 0, g->prismarineBricks, g->prismarineBricks);
            if (setting->presence[kNorth]) {
                setAirAndWater(3, 1, 7, 4, 2, 7);
            }
            if (setting->presence[kWest]) {
                setAirAndWater(0, 1, 3, 1, 2, 4);
            }
            if (setting->presence[kEast]) {
                setAirAndWater(6, 1, 3, 7, 2, 4);
            }
            
        }

void Piece::towerSection(bool bl, int i) {


            int j = 24;
            if (visible(i, 0, i + 23, 20)) {
                int m;
                int k;
                fillOutline(i + 0, 0, 0, i + 24, 0, 20, g->prismarine, g->prismarine);
                setAirAndWater(i + 0, 1, 0, i + 24, 10, 20);
                for (k = 0; k < 4; ++k) {
                    fillOutline(i + k, k + 1, k, i + k, k + 1, 20, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(i + k + 7, k + 5, k + 7, i + k + 7, k + 5, 20, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(i + 17 - k, k + 5, k + 7, i + 17 - k, k + 5, 20, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(i + 24 - k, k + 1, k, i + 24 - k, k + 1, 20, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(i + k + 1, k + 1, k, i + 23 - k, k + 1, k, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(i + k + 8, k + 5, k + 7, i + 16 - k, k + 5, k + 7, g->prismarineBricks, g->prismarineBricks);
                }
                fillOutline(i + 4, 4, 4, i + 6, 4, 20, g->prismarine, g->prismarine);
                fillOutline(i + 7, 4, 4, i + 17, 4, 6, g->prismarine, g->prismarine);
                fillOutline(i + 18, 4, 4, i + 20, 4, 20, g->prismarine, g->prismarine);
                fillOutline(i + 11, 8, 11, i + 13, 8, 20, g->prismarine, g->prismarine);
                addBlock(i + 12, 9, 12, g->prismarineBricks);
                addBlock(i + 12, 9, 15, g->prismarineBricks);
                addBlock(i + 12, 9, 18, g->prismarineBricks);
                k = i + (bl ? 19 : 5);
                int l = i + (bl ? 5 : 19);
                for (m = 20; m >= 5; m -= 3) {
                    addBlock(k, 5, m, g->prismarineBricks);
                }
                for (m = 19; m >= 7; m -= 3) {
                    addBlock(l, 5, m, g->prismarineBricks);
                }
                for (m = 0; m < 4; ++m) {
                    int n = bl ? i + 24 - (17 - m * 3) : i + 17 - m * 3;
                    addBlock(n, 5, 5, g->prismarineBricks);
                }
                addBlock(l, 5, 5, g->prismarineBricks);
                fillOutline(i + 11, 1, 12, i + 13, 7, 12, g->prismarine, g->prismarine);
                fillOutline(i + 12, 1, 11, i + 12, 7, 13, g->prismarine, g->prismarine);
            }
        

}

void Piece::gallerySection() {


            if (visible(22, 5, 35, 17)) {
                setAirAndWater(25, 0, 0, 32, 8, 20);
                for (int i = 0; i < 4; ++i) {
                    fillOutline(24, 2, 5 + i * 4, 24, 4, 5 + i * 4, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(22, 4, 5 + i * 4, 23, 4, 5 + i * 4, g->prismarineBricks, g->prismarineBricks);
                    addBlock(25, 5, 5 + i * 4, g->prismarineBricks);
                    addBlock(26, 6, 5 + i * 4, g->prismarineBricks);
                    addBlock(26, 5, 5 + i * 4, g->seaLantern);
                    fillOutline(33, 2, 5 + i * 4, 33, 4, 5 + i * 4, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(34, 4, 5 + i * 4, 35, 4, 5 + i * 4, g->prismarineBricks, g->prismarineBricks);
                    addBlock(32, 5, 5 + i * 4, g->prismarineBricks);
                    addBlock(31, 6, 5 + i * 4, g->prismarineBricks);
                    addBlock(31, 5, 5 + i * 4, g->seaLantern);
                    fillOutline(27, 6, 5 + i * 4, 30, 6, 5 + i * 4, g->prismarine, g->prismarine);
                }
            }
        

}

void Piece::facadeSection() {


            if (visible(15, 20, 42, 21)) {
                int i;
                fillOutline(15, 0, 21, 42, 0, 21, g->prismarine, g->prismarine);
                setAirAndWater(26, 1, 21, 31, 3, 21);
                fillOutline(21, 12, 21, 36, 12, 21, g->prismarine, g->prismarine);
                fillOutline(17, 11, 21, 40, 11, 21, g->prismarine, g->prismarine);
                fillOutline(16, 10, 21, 41, 10, 21, g->prismarine, g->prismarine);
                fillOutline(15, 7, 21, 42, 9, 21, g->prismarine, g->prismarine);
                fillOutline(16, 6, 21, 41, 6, 21, g->prismarine, g->prismarine);
                fillOutline(17, 5, 21, 40, 5, 21, g->prismarine, g->prismarine);
                fillOutline(21, 4, 21, 36, 4, 21, g->prismarine, g->prismarine);
                fillOutline(22, 3, 21, 26, 3, 21, g->prismarine, g->prismarine);
                fillOutline(31, 3, 21, 35, 3, 21, g->prismarine, g->prismarine);
                fillOutline(23, 2, 21, 25, 2, 21, g->prismarine, g->prismarine);
                fillOutline(32, 2, 21, 34, 2, 21, g->prismarine, g->prismarine);
                fillOutline(28, 4, 20, 29, 4, 21, g->prismarineBricks, g->prismarineBricks);
                addBlock(27, 3, 21, g->prismarineBricks);
                addBlock(30, 3, 21, g->prismarineBricks);
                addBlock(26, 2, 21, g->prismarineBricks);
                addBlock(31, 2, 21, g->prismarineBricks);
                addBlock(25, 1, 21, g->prismarineBricks);
                addBlock(32, 1, 21, g->prismarineBricks);
                for (i = 0; i < 7; ++i) {
                    addBlock(28 - i, 6 + i, 21, g->darkPrismarine);
                    addBlock(29 + i, 6 + i, 21, g->darkPrismarine);
                }
                for (i = 0; i < 4; ++i) {
                    addBlock(28 - i, 9 + i, 21, g->darkPrismarine);
                    addBlock(29 + i, 9 + i, 21, g->darkPrismarine);
                }
                addBlock(28, 12, 21, g->darkPrismarine);
                addBlock(29, 12, 21, g->darkPrismarine);
                for (i = 0; i < 3; ++i) {
                    addBlock(22 - i * 2, 8, 21, g->darkPrismarine);
                    addBlock(22 - i * 2, 9, 21, g->darkPrismarine);
                    addBlock(35 + i * 2, 8, 21, g->darkPrismarine);
                    addBlock(35 + i * 2, 9, 21, g->darkPrismarine);
                }
                setAirAndWater(15, 13, 21, 42, 15, 21);
                setAirAndWater(15, 1, 21, 15, 6, 21);
                setAirAndWater(16, 1, 21, 16, 5, 21);
                setAirAndWater(17, 1, 21, 20, 4, 21);
                setAirAndWater(21, 1, 21, 21, 3, 21);
                setAirAndWater(22, 1, 21, 22, 2, 21);
                setAirAndWater(23, 1, 21, 24, 1, 21);
                setAirAndWater(42, 1, 21, 42, 6, 21);
                setAirAndWater(41, 1, 21, 41, 5, 21);
                setAirAndWater(37, 1, 21, 40, 4, 21);
                setAirAndWater(36, 1, 21, 36, 3, 21);
                setAirAndWater(33, 1, 21, 34, 1, 21);
                setAirAndWater(35, 1, 21, 35, 2, 21);
            }
        

}

void Piece::rotundaSection() {


            if (visible(21, 21, 36, 36)) {
                fillOutline(21, 0, 22, 36, 0, 36, g->prismarine, g->prismarine);
                setAirAndWater(21, 1, 22, 36, 23, 36);
                for (int i = 0; i < 4; ++i) {
                    fillOutline(21 + i, 13 + i, 21 + i, 36 - i, 13 + i, 21 + i, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(21 + i, 13 + i, 36 - i, 36 - i, 13 + i, 36 - i, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(21 + i, 13 + i, 22 + i, 21 + i, 13 + i, 35 - i, g->prismarineBricks, g->prismarineBricks);
                    fillOutline(36 - i, 13 + i, 22 + i, 36 - i, 13 + i, 35 - i, g->prismarineBricks, g->prismarineBricks);
                }
                fillOutline(25, 16, 25, 32, 16, 32, g->prismarine, g->prismarine);
                fillOutline(25, 17, 25, 25, 19, 25, g->prismarineBricks, g->prismarineBricks);
                fillOutline(32, 17, 25, 32, 19, 25, g->prismarineBricks, g->prismarineBricks);
                fillOutline(25, 17, 32, 25, 19, 32, g->prismarineBricks, g->prismarineBricks);
                fillOutline(32, 17, 32, 32, 19, 32, g->prismarineBricks, g->prismarineBricks);
                addBlock(26, 20, 26, g->prismarineBricks);
                addBlock(27, 21, 27, g->prismarineBricks);
                addBlock(27, 20, 27, g->seaLantern);
                addBlock(26, 20, 31, g->prismarineBricks);
                addBlock(27, 21, 30, g->prismarineBricks);
                addBlock(27, 20, 30, g->seaLantern);
                addBlock(31, 20, 31, g->prismarineBricks);
                addBlock(30, 21, 30, g->prismarineBricks);
                addBlock(30, 20, 30, g->seaLantern);
                addBlock(31, 20, 26, g->prismarineBricks);
                addBlock(30, 21, 27, g->prismarineBricks);
                addBlock(30, 20, 27, g->seaLantern);
                fillOutline(28, 21, 27, 29, 21, 27, g->prismarine, g->prismarine);
                fillOutline(27, 21, 28, 27, 21, 29, g->prismarine, g->prismarine);
                fillOutline(28, 21, 30, 29, 21, 30, g->prismarine, g->prismarine);
                fillOutline(30, 21, 28, 30, 21, 29, g->prismarine, g->prismarine);
            }
        

}

void Piece::cloisterSection() {


            int i;
            if (visible(0, 21, 6, 58)) {
                fillOutline(0, 0, 21, 6, 0, 57, g->prismarine, g->prismarine);
                setAirAndWater(0, 1, 21, 6, 7, 57);
                fillOutline(4, 4, 21, 6, 4, 53, g->prismarine, g->prismarine);
                for (i = 0; i < 4; ++i) {
                    fillOutline(i, i + 1, 21, i, i + 1, 57 - i, g->prismarineBricks, g->prismarineBricks);
                }
                for (i = 23; i < 53; i += 3) {
                    addBlock(5, 5, i, g->prismarineBricks);
                }
                addBlock(5, 5, 52, g->prismarineBricks);
                for (i = 0; i < 4; ++i) {
                    fillOutline(i, i + 1, 21, i, i + 1, 57 - i, g->prismarineBricks, g->prismarineBricks);
                }
                fillOutline(4, 1, 52, 6, 3, 52, g->prismarine, g->prismarine);
                fillOutline(5, 1, 51, 5, 3, 53, g->prismarine, g->prismarine);
            }
            if (visible(51, 21, 58, 58)) {
                fillOutline(51, 0, 21, 57, 0, 57, g->prismarine, g->prismarine);
                setAirAndWater(51, 1, 21, 57, 7, 57);
                fillOutline(51, 4, 21, 53, 4, 53, g->prismarine, g->prismarine);
                for (i = 0; i < 4; ++i) {
                    fillOutline(57 - i, i + 1, 21, 57 - i, i + 1, 57 - i, g->prismarineBricks, g->prismarineBricks);
                }
                for (i = 23; i < 53; i += 3) {
                    addBlock(52, 5, i, g->prismarineBricks);
                }
                addBlock(52, 5, 52, g->prismarineBricks);
                fillOutline(51, 1, 52, 53, 3, 52, g->prismarine, g->prismarine);
                fillOutline(52, 1, 51, 52, 3, 53, g->prismarine, g->prismarine);
            }
            if (visible(0, 51, 57, 57)) {
                fillOutline(7, 0, 51, 50, 0, 57, g->prismarine, g->prismarine);
                setAirAndWater(7, 1, 51, 50, 10, 57);
                for (i = 0; i < 4; ++i) {
                    fillOutline(i + 1, i + 1, 57 - i, 56 - i, i + 1, 57 - i, g->prismarineBricks, g->prismarineBricks);
                }
            }
        

}

void Piece::promenadeSection() {


            int i;
            if (visible(7, 21, 13, 50)) {
                fillOutline(7, 0, 21, 13, 0, 50, g->prismarine, g->prismarine);
                setAirAndWater(7, 1, 21, 13, 10, 50);
                fillOutline(11, 8, 21, 13, 8, 53, g->prismarine, g->prismarine);
                for (i = 0; i < 4; ++i) {
                    fillOutline(i + 7, i + 5, 21, i + 7, i + 5, 54, g->prismarineBricks, g->prismarineBricks);
                }
                for (i = 21; i <= 45; i += 3) {
                    addBlock(12, 9, i, g->prismarineBricks);
                }
            }
            if (visible(44, 21, 50, 54)) {
                fillOutline(44, 0, 21, 50, 0, 50, g->prismarine, g->prismarine);
                setAirAndWater(44, 1, 21, 50, 10, 50);
                fillOutline(44, 8, 21, 46, 8, 53, g->prismarine, g->prismarine);
                for (i = 0; i < 4; ++i) {
                    fillOutline(50 - i, i + 5, 21, 50 - i, i + 5, 54, g->prismarineBricks, g->prismarineBricks);
                }
                for (i = 21; i <= 45; i += 3) {
                    addBlock(45, 9, i, g->prismarineBricks);
                }
            }
            if (visible(8, 44, 49, 54)) {
                fillOutline(14, 0, 44, 43, 0, 50, g->prismarine, g->prismarine);
                setAirAndWater(14, 1, 44, 43, 10, 50);
                for (i = 12; i <= 45; i += 3) {
                    addBlock(i, 9, 45, g->prismarineBricks);
                    addBlock(i, 9, 52, g->prismarineBricks);
                    if (i != 12 && i != 18 && i != 24 && i != 33 && i != 39 && i != 45) continue;
                    addBlock(i, 9, 47, g->prismarineBricks);
                    addBlock(i, 9, 50, g->prismarineBricks);
                    addBlock(i, 10, 45, g->prismarineBricks);
                    addBlock(i, 10, 46, g->prismarineBricks);
                    addBlock(i, 10, 51, g->prismarineBricks);
                    addBlock(i, 10, 52, g->prismarineBricks);
                    addBlock(i, 11, 47, g->prismarineBricks);
                    addBlock(i, 11, 50, g->prismarineBricks);
                    addBlock(i, 12, 48, g->prismarineBricks);
                    addBlock(i, 12, 49, g->prismarineBricks);
                }
                for (i = 0; i < 3; ++i) {
                    fillOutline(8 + i, 5 + i, 54, 49 - i, 5 + i, 54, g->prismarine, g->prismarine);
                }
                fillOutline(11, 8, 54, 46, 8, 54, g->prismarineBricks, g->prismarineBricks);
                fillOutline(14, 8, 44, 43, 8, 53, g->prismarine, g->prismarine);
            }
        

}

void Piece::sanctumSection() {


            int i;
            if (visible(14, 21, 20, 43)) {
                fillOutline(14, 0, 21, 20, 0, 43, g->prismarine, g->prismarine);
                setAirAndWater(14, 1, 22, 20, 14, 43);
                fillOutline(18, 12, 22, 20, 12, 39, g->prismarine, g->prismarine);
                fillOutline(18, 12, 21, 20, 12, 21, g->prismarineBricks, g->prismarineBricks);
                for (i = 0; i < 4; ++i) {
                    fillOutline(i + 14, i + 9, 21, i + 14, i + 9, 43 - i, g->prismarineBricks, g->prismarineBricks);
                }
                for (i = 23; i <= 39; i += 3) {
                    addBlock(19, 13, i, g->prismarineBricks);
                }
            }
            if (visible(37, 21, 43, 43)) {
                fillOutline(37, 0, 21, 43, 0, 43, g->prismarine, g->prismarine);
                setAirAndWater(37, 1, 22, 43, 14, 43);
                fillOutline(37, 12, 22, 39, 12, 39, g->prismarine, g->prismarine);
                fillOutline(37, 12, 21, 39, 12, 21, g->prismarineBricks, g->prismarineBricks);
                for (i = 0; i < 4; ++i) {
                    fillOutline(43 - i, i + 9, 21, 43 - i, i + 9, 43 - i, g->prismarineBricks, g->prismarineBricks);
                }
                for (i = 23; i <= 39; i += 3) {
                    addBlock(38, 13, i, g->prismarineBricks);
                }
            }
            if (visible(15, 37, 42, 43)) {
                fillOutline(21, 0, 37, 36, 0, 43, g->prismarine, g->prismarine);
                setAirAndWater(21, 1, 37, 36, 14, 43);
                fillOutline(21, 12, 37, 36, 12, 39, g->prismarine, g->prismarine);
                for (i = 0; i < 4; ++i) {
                    fillOutline(15 + i, i + 9, 43 - i, 42 - i, i + 9, 43 - i, g->prismarineBricks, g->prismarineBricks);
                }
                for (i = 21; i <= 36; i += 3) {
                    addBlock(i, 13, 38, g->prismarineBricks);
                }
            }
        

}



} // namespace

void OceanMonumentGenerator::generate(StructureContext& context) {
    TemplateFeature::forEachStart(
        context,
        /*spacing*/ 32, /*separation*/ 5, /*seedModifier*/ 10387313,
        /*scanChunks*/ 3,
        [&](int wx, int wz) {
            // OceanMonumentFeature.shouldStartAt
            if (!areaPredicate(context, wx, wz, 16, hasMonumentFeature))
                return false;
            return areaPredicate(context, wx, wz, 29, isOceanOrRiver);
        },
        [&](int startWorldX, int startWorldZ) {
            ::Random rng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ, kMonumentSalt);
            MonumentGen g(context, rng);
            g.build(startWorldX, startWorldZ);
            g.base.gen();
        });
}

} // namespace world::structure
