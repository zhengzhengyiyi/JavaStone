#include "world/structure/WoodlandMansionGenerator.h"

#include "world/structure/TemplateFeature.h"
#include "world/ChunkSerializer.h"
#include "world/StructureEntitySpawns.h"
#include "world/ChestLoot.h"
#include "util/Random.h"
#include "util/math/Direction.h"
#include "block/Blocks.h"

#include <algorithm>
#include <array>
#include <limits>
#include <string>
#include <utility>
#include <vector>

namespace world::structure {

namespace {

using util::math::Direction;
using util::math::DirectionUtils;

// Java Direction.Type.HORIZONTAL iteration order (by idHorizontal):
// NORTH, EAST, SOUTH, WEST — differs from DirectionUtils::HORIZONTAL.
// Java Direction.Type.HORIZONTAL iterates Direction.values() order:
// NORTH, SOUTH, WEST, EAST (not compass order) — matters for RNG draws.
constexpr std::array<Direction, 4> kJavaHorizontal = {
    Direction::NORTH, Direction::SOUTH, Direction::WEST, Direction::EAST};

int offX(Direction d) { return DirectionUtils::getOffsetX(d); }
int offZ(Direction d) { return DirectionUtils::getOffsetZ(d); }

// Java BlockRotation.rotate(Direction).
Direction rotDir(Direction d, int rot) {
    switch (((rot % 4) + 4) % 4) {
        case 1: return DirectionUtils::rotateClockwise(d);
        case 2: return DirectionUtils::getOpposite(d);
        case 3: return DirectionUtils::rotateCounterclockwise(d);
        default: return d;
    }
}

// Java BlockPos.rotate(BlockRotation) on the horizontal plane:
// CW90 -> (-z, x), CW180 -> (-x, -z), CCW90 -> (z, -x).
std::pair<int, int> rotOffset(int x, int z, int rot) {
    switch (((rot % 4) + 4) % 4) {
        case 1: return {-z, x};
        case 2: return {-x, -z};
        case 3: return {z, -x};
        default: return {x, z};
    }
}

const char* facingName(Direction d) {
    switch (d) {
        case Direction::NORTH: return "north";
        case Direction::SOUTH: return "south";
        case Direction::EAST: return "east";
        case Direction::WEST: return "west";
        default: return "north";
    }
}

struct Pos {
    int x = 0, y = 0, z = 0;
    Pos up(int n) const { return {x, y + n, z}; }
    Pos offset(Direction d, int n) const {
        return {x + offX(d) * n, y, z + offZ(d) * n};
    }
};

// ---------------------------------------------------------------------------
// class_3478 — int grid, field_15454 = x size, field_15453 = z size,
// field_15452 = out-of-bounds fill.
// ---------------------------------------------------------------------------
struct IntGrid {
    int sx = 0, sz = 0, fill = 0;
    std::vector<int> a;

    IntGrid() = default;
    // Java class_3478: the backing array is a zero-initialised int[][];
    // the ctor's third arg is ONLY the out-of-bounds return value
    // (method_15066), never the cell fill.
    IntGrid(int x, int z, int f) : sx(x), sz(z), fill(f), a(x * z, 0) {}

    void set(int x, int z, int v) {          // method_15065
        if (x >= 0 && x < sx && z >= 0 && z < sz) a[x * sz + z] = v;
    }
    void fillRect(int x1, int z1, int x2, int z2, int v) { // method_15062
        for (int z = z1; z <= z2; ++z)
            for (int x = x1; x <= x2; ++x) set(x, z, v);
    }
    int get(int x, int z) const {            // method_15066
        if (x >= 0 && x < sx && z >= 0 && z < sz) return a[x * sz + z];
        return fill;
    }
    void setIf(int x, int z, int cur, int v) { // method_15061
        if (get(x, z) == cur) set(x, z, v);
    }
    bool has4(int x, int z, int v) const {   // method_15067
        return get(x - 1, z) == v || get(x + 1, z) == v ||
               get(x, z + 1) == v || get(x, z - 1) == v;
    }
};

bool isRoomCell(int v) {                    // method_15047
    return v == 1 || v == 2 || v == 3 || v == 4;
}

// ---------------------------------------------------------------------------
// class_3474 — mansion floor-plan generator.
// ---------------------------------------------------------------------------
struct MansionLayoutGen {
    ::Random& rng;
    IntGrid floorPlan;                    // field_15440
    IntGrid thirdFloor;                   // field_15439
    std::array<IntGrid, 3> roomGrids;     // field_15443
    static constexpr int kAnchorX = 7;    // field_15442
    static constexpr int kAnchorZ = 4;    // field_15441

    explicit MansionLayoutGen(::Random& r) : rng(r), floorPlan(11, 11, 5) {
        floorPlan.fillRect(kAnchorX, kAnchorZ, kAnchorX + 1, kAnchorZ + 1, 3);
        floorPlan.fillRect(kAnchorX - 1, kAnchorZ, kAnchorX - 1, kAnchorZ + 1, 2);
        floorPlan.fillRect(kAnchorX + 2, kAnchorZ - 2, kAnchorX + 3, kAnchorZ + 3, 5);
        floorPlan.fillRect(kAnchorX + 1, kAnchorZ - 2, kAnchorX + 1, kAnchorZ - 1, 1);
        floorPlan.fillRect(kAnchorX + 1, kAnchorZ + 2, kAnchorX + 1, kAnchorZ + 3, 1);
        floorPlan.set(kAnchorX - 1, kAnchorZ - 1, 1);
        floorPlan.set(kAnchorX - 1, kAnchorZ + 2, 1);
        floorPlan.fillRect(0, 0, 11, 1, 5);
        floorPlan.fillRect(0, 9, 11, 11, 5);

        carveCorridor(floorPlan, kAnchorX, kAnchorZ - 2, Direction::WEST, 6);
        carveCorridor(floorPlan, kAnchorX, kAnchorZ + 3, Direction::WEST, 6);
        carveCorridor(floorPlan, kAnchorX - 2, kAnchorZ - 1, Direction::WEST, 3);
        carveCorridor(floorPlan, kAnchorX - 2, kAnchorZ + 2, Direction::WEST, 3);
        while (fillHoles(floorPlan)) {}

        for (auto& g : roomGrids) g = IntGrid(11, 11, 5);
        assignRooms(floorPlan, roomGrids[0]);
        assignRooms(floorPlan, roomGrids[1]);
        roomGrids[0].fillRect(kAnchorX + 1, kAnchorZ, kAnchorX + 1, kAnchorZ + 1,
                              0x800000);
        roomGrids[1].fillRect(kAnchorX + 1, kAnchorZ, kAnchorX + 1, kAnchorZ + 1,
                              0x800000);

        thirdFloor = IntGrid(floorPlan.sx, floorPlan.sz, 5);
        buildThirdFloor();
        assignRooms(thirdFloor, roomGrids[2]);
    }

    // method_15039 — (field_15443[k].get(i,j) & 0xFFFF) == l; arg unused.
    bool roomIdMatches(int x, int z, int floor, int id) const {
        return (roomGrids[floor].get(x, z) & 0xFFFF) == id;
    }

    // method_15040 — first horizontal neighbour sharing room `id` on `floor`.
    bool findDoorDir(int x, int z, int floor, int id, Direction& out) const {
        for (Direction d : kJavaHorizontal) {
            if (roomIdMatches(x + offX(d), z + offZ(d), floor, id)) {
                out = d;
                return true;
            }
        }
        return false;
    }

    // method_15045 — recursive corridor carve.
    void carveCorridor(IntGrid& g, int x, int z, Direction dir, int depth) {
        if (depth <= 0) return;
        g.set(x, z, 1);
        g.setIf(x + offX(dir), z + offZ(dir), 0, 1);
        for (int l = 0; l < 8; ++l) {
            Direction d2 = kJavaHorizontal[rng.nextInt(4)];
            if (d2 == DirectionUtils::getOpposite(dir) ||
                (d2 == Direction::EAST && rng.nextBoolean())) continue;
            const int mx = x + offX(dir), mz = z + offZ(dir);
            if (g.get(mx + offX(d2), mz + offZ(d2)) != 0 ||
                g.get(mx + offX(d2) * 2, mz + offZ(d2) * 2) != 0) continue;
            carveCorridor(g, x + offX(dir) + offX(d2),
                          z + offZ(dir) + offZ(d2), d2, depth - 1);
            break;
        }
        const Direction cw = DirectionUtils::rotateClockwise(dir);
        const Direction ccw = DirectionUtils::rotateCounterclockwise(dir);
        g.setIf(x + offX(cw), z + offZ(cw), 0, 2);
        g.setIf(x + offX(ccw), z + offZ(ccw), 0, 2);
        g.setIf(x + offX(dir) + offX(cw), z + offZ(dir) + offZ(cw), 0, 2);
        g.setIf(x + offX(dir) + offX(ccw), z + offZ(dir) + offZ(ccw), 0, 2);
        g.setIf(x + offX(dir) * 2, z + offZ(dir) * 2, 0, 2);
        g.setIf(x + offX(cw) * 2, z + offZ(cw) * 2, 0, 2);
        g.setIf(x + offX(ccw) * 2, z + offZ(ccw) * 2, 0, 2);
    }

    // method_15046 — promote void cells ringed by room/corridor cells.
    bool fillHoles(IntGrid& g) {
        bool changed = false;
        for (int z = 0; z < g.sz; ++z) {
            for (int x = 0; x < g.sx; ++x) {
                if (g.get(x, z) != 0) continue;
                int k = 0;
                k += isRoomCell(g.get(x + 1, z)) ? 1 : 0;
                k += isRoomCell(g.get(x - 1, z)) ? 1 : 0;
                k += isRoomCell(g.get(x, z + 1)) ? 1 : 0;
                k += isRoomCell(g.get(x, z - 1)) ? 1 : 0;
                if (k >= 3) {
                    g.set(x, z, 2);
                    changed = true;
                    continue;
                }
                if (k != 2) continue;
                int l = 0;
                l += isRoomCell(g.get(x + 1, z + 1)) ? 1 : 0;
                l += isRoomCell(g.get(x - 1, z + 1)) ? 1 : 0;
                l += isRoomCell(g.get(x + 1, z - 1)) ? 1 : 0;
                l += isRoomCell(g.get(x - 1, z - 1)) ? 1 : 0;
                if (l > 1) continue;
                g.set(x, z, 2);
                changed = true;
            }
        }
        return changed;
    }

    // method_15048 — derive the third-floor plan from floor-1 medium rooms.
    void buildThirdFloor() {
        std::vector<std::pair<int, int>> list;
        IntGrid& lv = roomGrids[1];
        for (int z = 0; z < thirdFloor.sz; ++z) {
            for (int x = 0; x < thirdFloor.sx; ++x) {
                const int k = lv.get(x, z);
                if ((k & 0xF0000) == 131072 && (k & 0x200000) == 0x200000)
                    list.emplace_back(x, z);
            }
        }
        if (list.empty()) {
            thirdFloor.fillRect(0, 0, thirdFloor.sx, thirdFloor.sz, 5);
            return;
        }
        const auto [px, pz] = list[static_cast<std::size_t>(
            rng.nextInt(static_cast<int>(list.size())))];
        const int j = lv.get(px, pz);
        lv.set(px, pz, j | 0x400000);
        Direction dir = Direction::NORTH;
        findDoorDir(px, pz, 1, j & 0xFFFF, dir);
        const int ex = px + offX(dir), ez = pz + offZ(dir);
        for (int z = 0; z < thirdFloor.sz; ++z) {
            for (int x = 0; x < thirdFloor.sx; ++x) {
                if (!isRoomCell(floorPlan.get(x, z))) {
                    thirdFloor.set(x, z, 5);
                    continue;
                }
                if (x == px && z == pz) {
                    thirdFloor.set(x, z, 3);
                    continue;
                }
                if (x == ex && z == ez) {
                    thirdFloor.set(x, z, 3);
                    roomGrids[2].set(x, z, 0x800000);
                }
            }
        }
        std::vector<Direction> exits;
        for (Direction d : kJavaHorizontal) {
            if (thirdFloor.get(ex + offX(d), ez + offZ(d)) == 0)
                exits.push_back(d);
        }
        if (exits.empty()) {
            thirdFloor.fillRect(0, 0, thirdFloor.sx, thirdFloor.sz, 5);
            lv.set(px, pz, j);
            return;
        }
        const Direction d3 = exits[static_cast<std::size_t>(
            rng.nextInt(static_cast<int>(exits.size())))];
        carveCorridor(thirdFloor, ex + offX(d3), ez + offZ(d3), d3, 4);
        while (fillHoles(thirdFloor)) {}
    }

    // method_15042 — assign room footprints over the value-2 cells.
    void assignRooms(IntGrid& g, IntGrid& out) {
        std::vector<std::pair<int, int>> cells;
        for (int z = 0; z < g.sz; ++z)
            for (int x = 0; x < g.sx; ++x)
                if (g.get(x, z) == 2) cells.emplace_back(x, z);
        for (int i = static_cast<int>(cells.size()) - 1; i > 0; --i) {
            const int j = rng.nextInt(i + 1);
            std::swap(cells[i], cells[j]);
        }
        int roomId = 10;
        for (const auto [k, l] : cells) {
            if (out.get(k, l) != 0) continue;
            int m = k, n = k, o = l, p = l;
            int q = 65536; // 1x1
            if (out.get(k + 1, l) == 0 && out.get(k, l + 1) == 0 &&
                out.get(k + 1, l + 1) == 0 &&
                g.get(k + 1, l) == 2 && g.get(k, l + 1) == 2 &&
                g.get(k + 1, l + 1) == 2) {
                ++n; ++p; q = 262144;
            } else if (out.get(k - 1, l) == 0 && out.get(k, l + 1) == 0 &&
                       out.get(k - 1, l + 1) == 0 &&
                       g.get(k - 1, l) == 2 && g.get(k, l + 1) == 2 &&
                       g.get(k - 1, l + 1) == 2) {
                --m; ++p; q = 262144;
            } else if (out.get(k - 1, l) == 0 && out.get(k, l - 1) == 0 &&
                       out.get(k - 1, l - 1) == 0 &&
                       g.get(k - 1, l) == 2 && g.get(k, l - 1) == 2 &&
                       g.get(k - 1, l - 1) == 2) {
                --m; --o; q = 262144;
            } else if (out.get(k + 1, l) == 0 && g.get(k + 1, l) == 2) {
                ++n; q = 131072;
            } else if (out.get(k, l + 1) == 0 && g.get(k, l + 1) == 2) {
                ++p; q = 131072;
            } else if (out.get(k - 1, l) == 0 && g.get(k - 1, l) == 2) {
                --m; q = 131072;
            } else if (out.get(k, l - 1) == 0 && g.get(k, l - 1) == 2) {
                --o; q = 131072;
            }
            int r = rng.nextBoolean() ? m : n;
            int s = rng.nextBoolean() ? o : p;
            int t = 0x200000;
            if (!g.has4(r, s, 1)) {
                r = (r == m) ? n : m;
                s = (s == o) ? p : o;
                if (!g.has4(r, s, 1)) {
                    s = (s == o) ? p : o;
                    if (!g.has4(r, s, 1)) {
                        r = (r == m) ? n : m;
                        s = (s == o) ? p : o;
                        if (!g.has4(r, s, 1)) {
                            t = 0;
                            r = m; s = o;
                        }
                    }
                }
            }
            for (int u = o; u <= p; ++u) {
                for (int v = m; v <= n; ++v) {
                    out.set(v, u, (v == r && u == s)
                                     ? (0x100000 | t | q | roomId)
                                     : (q | roomId));
                }
            }
            ++roomId;
        }
    }
};

// ---------------------------------------------------------------------------
// Room pools — FirstFloorRoomPool / SecondFloorRoomPool /
// ThirdFloorRoomPool (extends second).
// ---------------------------------------------------------------------------
struct RoomPool {
    int floor;
    explicit RoomPool(int f) : floor(f) {}
    bool upper() const { return floor > 0; }

    std::string smallRoom(::Random& r) const {
        return upper() ? "1x1_b" + std::to_string(r.nextInt(4) + 1)
                       : "1x1_a" + std::to_string(r.nextInt(5) + 1);
    }
    std::string smallSecret(::Random& r) const {
        return "1x1_as" + std::to_string(r.nextInt(4) + 1);
    }
    std::string medFunctional(::Random& r, bool stairs) const {
        if (!upper()) return "1x2_a" + std::to_string(r.nextInt(9) + 1);
        if (stairs) return "1x2_c_stairs";
        return "1x2_c" + std::to_string(r.nextInt(4) + 1);
    }
    std::string medGeneric(::Random& r, bool stairs) const {
        if (!upper()) return "1x2_b" + std::to_string(r.nextInt(5) + 1);
        if (stairs) return "1x2_d_stairs";
        return "1x2_d" + std::to_string(r.nextInt(5) + 1);
    }
    std::string medSecret(::Random& r) const {
        return upper() ? "1x2_se" + std::to_string(r.nextInt(1) + 1)
                       : "1x2_s" + std::to_string(r.nextInt(2) + 1);
    }
    std::string bigRoom(::Random& r) const {
        return upper() ? "2x2_b" + std::to_string(r.nextInt(5) + 1)
                       : "2x2_a" + std::to_string(r.nextInt(4) + 1);
    }
    std::string bigSecret(::Random&) const { return "2x2_s1"; }
};

// ---------------------------------------------------------------------------
// LayoutGenerator.
// ---------------------------------------------------------------------------
struct PieceDef {
    std::string tpl;
    Pos pos;
    int rot = 0;     // composed BlockRotation
    int mirror = 0;  // BlockMirror as int (0 NONE, 1 LEFT_RIGHT, 2 FRONT_BACK)
};

struct GenPiece {   // Java GenerationPiece — mutable during wall tracing
    int rot = 0;
    Pos pos;
    std::string tpl;
};

struct MansionBuilder {
    ::Random& rng;
    int globalRot;
    int field_15446; // field_15442 + 1 = 8
    int field_15445; // field_15441 + 1 = 5
    std::vector<PieceDef>& pieces;

    MansionBuilder(::Random& r, int rot, std::vector<PieceDef>& out)
        : rng(r), globalRot(((rot % 4) + 4) % 4),
          field_15446(MansionLayoutGen::kAnchorX + 1),
          field_15445(MansionLayoutGen::kAnchorZ + 1), pieces(out) {}

    Direction rotGlobal(Direction d) const { return rotDir(d, globalRot); }
    Pos offsetRot(const Pos& p, Direction d, int n) const {
        return p.offset(rotGlobal(d), n);
    }
    void push(const std::string& tpl, const Pos& p, int rot, int mirror = 0) {
        pieces.push_back({tpl, p, ((rot % 4) + 4) % 4, mirror});
    }

    // method_15162 — Structure.transform inside an i x j box.
    static Pos transformPos(Pos p, int mirror, int rot, int i, int j) {
        const int k = mirror == 2 ? --i : 0;  // FRONT_BACK
        const int l = mirror == 1 ? --j : 0;  // LEFT_RIGHT
        switch (((rot % 4) + 4) % 4) {
            case 1: return {p.x + (j - l), p.y, p.z + k};
            case 2: return {p.x + (i - k), p.y, p.z + (j - l)};
            case 3: return {p.x + l, p.y, p.z + (i - k)};
            default: return {p.x + k, p.y, p.z + l};
        }
    }

    // addEntrance
    void addEntrance(GenPiece& gp) {
        const Direction d = rotDir(Direction::WEST, gp.rot);
        push("entrance", gp.pos.offset(d, 9), gp.rot);
        gp.pos = gp.pos.offset(rotDir(Direction::SOUTH, gp.rot), 16);
    }

    // method_15052 — wall_flat / wall_window segment step.
    void genStep(GenPiece& gp) {
        push(gp.tpl, gp.pos.offset(rotDir(Direction::EAST, gp.rot), 7), gp.rot);
        gp.pos = gp.pos.offset(rotDir(Direction::SOUTH, gp.rot), 8);
    }

    // method_15058 — wall corner step.
    void genCorner(GenPiece& gp) {
        gp.pos = gp.pos.offset(rotDir(Direction::SOUTH, gp.rot), -1);
        push("wall_corner", gp.pos, gp.rot);
        gp.pos = gp.pos.offset(rotDir(Direction::SOUTH, gp.rot), -7);
        gp.pos = gp.pos.offset(rotDir(Direction::WEST, gp.rot), -6);
        gp.rot = (gp.rot + 1) & 3;
    }

    // method_15060 — inner corner step.
    void genInnerCorner(GenPiece& gp) {
        gp.pos = gp.pos.offset(rotDir(Direction::SOUTH, gp.rot), 6);
        gp.pos = gp.pos.offset(rotDir(Direction::EAST, gp.rot), 8);
        gp.rot = (gp.rot + 3) & 3;
    }

    // addRoof — traces the exterior wall ring of one floor plan.
    void addRoof(GenPiece& gp, const IntGrid& g, Direction dir,
                 int i, int j, int k, int l) {
        int m = i, n = j;
        Direction direction = dir;
        const Direction dir0 = dir;
        do {
            const Direction fwd = direction;
            if (!isRoomCell(g.get(m + offX(fwd), n + offZ(fwd)))) {
                genCorner(gp);
                direction = DirectionUtils::rotateClockwise(direction);
                if (m == k && n == l && dir0 == direction) continue;
                genStep(gp);
                continue;
            }
            const Direction ccw =
                DirectionUtils::rotateCounterclockwise(direction);
            if (isRoomCell(g.get(m + offX(fwd) + offX(ccw),
                               n + offZ(fwd) + offZ(ccw)))) {
                genInnerCorner(gp);
                m += offX(fwd);
                n += offZ(fwd);
                direction = ccw;
                continue;
            }
            m += offX(fwd);
            n += offZ(fwd);
            if (m == k && n == l && dir0 == direction) continue;
            genStep(gp);
        } while (m != k || n != l || dir0 != direction);
    }

    // method_15055 — roof tiles, roof fronts, parapet walls, roof corners.
    void roofAndWalls(const Pos& base, const IntGrid& lv, const IntGrid* lv2) {
        auto cellPos = [&](int zi, int xi) {
            Pos p = base;
            p = offsetRot(p, Direction::SOUTH, 8 + (zi - field_15445) * 8);
            p = offsetRot(p, Direction::EAST, (xi - field_15446) * 8);
            return p;
        };
        // Roof tiles + fronts (skips cells covered by the floor above).
        for (int zi = 0; zi < lv.sz; ++zi) {
            for (int xi = 0; xi < lv.sx; ++xi) {
                const bool upper = lv2 && isRoomCell(lv2->get(xi, zi));
                if (!isRoomCell(lv.get(xi, zi)) || upper) continue;
                const Pos p = cellPos(zi, xi);
                push("roof", p.up(3), globalRot);
                if (!isRoomCell(lv.get(xi + 1, zi)))
                    push("roof_front",
                         p.offset(rotGlobal(Direction::EAST), 6), globalRot);
                if (!isRoomCell(lv.get(xi - 1, zi))) {
                    Pos q = p.offset(rotGlobal(Direction::EAST), 0)
                               .offset(rotGlobal(Direction::SOUTH), 7);
                    push("roof_front", q, (globalRot + 2) & 3);
                }
                if (!isRoomCell(lv.get(xi, zi - 1))) {
                    Pos q = p.offset(rotGlobal(Direction::WEST), 1);
                    push("roof_front", q, (globalRot + 3) & 3);
                }
                if (isRoomCell(lv.get(xi, zi + 1))) continue;
                Pos q = p.offset(rotGlobal(Direction::EAST), 6)
                           .offset(rotGlobal(Direction::SOUTH), 6);
                push("roof_front", q, (globalRot + 1) & 3);
            }
        }
        if (!lv2) return;
        // Parapet walls + corners where both grids have cells.
        for (int zi = 0; zi < lv.sz; ++zi) {
            for (int xi = 0; xi < lv.sx; ++xi) {
                if (!isRoomCell(lv.get(xi, zi)) ||
                    !isRoomCell(lv2->get(xi, zi))) continue;
                const Pos p = cellPos(zi, xi);
                if (!isRoomCell(lv.get(xi + 1, zi)))
                    push("small_wall",
                         p.offset(rotGlobal(Direction::EAST), 7), globalRot);
                if (!isRoomCell(lv.get(xi - 1, zi))) {
                    Pos q = p.offset(rotGlobal(Direction::WEST), 1)
                               .offset(rotGlobal(Direction::SOUTH), 6);
                    push("small_wall", q, (globalRot + 2) & 3);
                }
                if (!isRoomCell(lv.get(xi, zi - 1))) {
                    Pos q = p.offset(rotGlobal(Direction::WEST), 0)
                               .offset(rotGlobal(Direction::NORTH), 1);
                    push("small_wall", q, (globalRot + 3) & 3);
                }
                if (!isRoomCell(lv.get(xi, zi + 1))) {
                    Pos q = p.offset(rotGlobal(Direction::EAST), 6)
                               .offset(rotGlobal(Direction::SOUTH), 7);
                    push("small_wall", q, (globalRot + 1) & 3);
                }
                if (!isRoomCell(lv.get(xi + 1, zi))) {
                    if (!isRoomCell(lv.get(xi, zi - 1))) {
                        Pos q = p.offset(rotGlobal(Direction::EAST), 7)
                                   .offset(rotGlobal(Direction::NORTH), 2);
                        push("small_wall_corner", q, globalRot);
                    }
                    if (!isRoomCell(lv.get(xi, zi + 1))) {
                        Pos q = p.offset(rotGlobal(Direction::EAST), 8)
                                   .offset(rotGlobal(Direction::SOUTH), 7);
                        push("small_wall_corner", q, (globalRot + 1) & 3);
                    }
                }
                if (isRoomCell(lv.get(xi - 1, zi))) continue;
                if (!isRoomCell(lv.get(xi, zi - 1))) {
                    Pos q = p.offset(rotGlobal(Direction::WEST), 2)
                               .offset(rotGlobal(Direction::NORTH), 1);
                    push("small_wall_corner", q, (globalRot + 3) & 3);
                }
                if (isRoomCell(lv.get(xi, zi + 1))) continue;
                Pos q = p.offset(rotGlobal(Direction::WEST), 1)
                           .offset(rotGlobal(Direction::SOUTH), 8);
                push("small_wall_corner", q, (globalRot + 2) & 3);
            }
        }
        // Roof corners / inner corners on the outer edge.
        for (int zi = 0; zi < lv.sz; ++zi) {
            for (int xi = 0; xi < lv.sx; ++xi) {
                const bool upper = lv2 && isRoomCell(lv2->get(xi, zi));
                if (!isRoomCell(lv.get(xi, zi)) || upper) continue;
                const Pos p = cellPos(zi, xi);
                if (!isRoomCell(lv.get(xi + 1, zi))) {
                    const Pos q = p.offset(rotGlobal(Direction::EAST), 6);
                    if (!isRoomCell(lv.get(xi, zi + 1))) {
                        push("roof_corner",
                             q.offset(rotGlobal(Direction::SOUTH), 6),
                             globalRot);
                    } else if (isRoomCell(lv.get(xi + 1, zi + 1))) {
                        push("roof_inner_corner",
                             q.offset(rotGlobal(Direction::SOUTH), 5),
                             globalRot);
                    }
                    if (!isRoomCell(lv.get(xi, zi - 1))) {
                        push("roof_corner", q, (globalRot + 3) & 3);
                    } else if (isRoomCell(lv.get(xi + 1, zi - 1))) {
                        Pos r = p.offset(rotGlobal(Direction::EAST), 9)
                                   .offset(rotGlobal(Direction::NORTH), 2);
                        push("roof_inner_corner", r, (globalRot + 1) & 3);
                    }
                }
                if (isRoomCell(lv.get(xi - 1, zi))) continue;
                const Pos q = p;
                if (!isRoomCell(lv.get(xi, zi + 1))) {
                    push("roof_corner",
                         q.offset(rotGlobal(Direction::SOUTH), 6),
                         (globalRot + 1) & 3);
                } else if (isRoomCell(lv.get(xi - 1, zi + 1))) {
                    Pos r = q.offset(rotGlobal(Direction::SOUTH), 8)
                               .offset(rotGlobal(Direction::WEST), 3);
                    push("roof_inner_corner", r, (globalRot + 3) & 3);
                }
                if (!isRoomCell(lv.get(xi, zi - 1))) {
                    push("roof_corner", q, (globalRot + 2) & 3);
                    continue;
                }
                if (!isRoomCell(lv.get(xi - 1, zi - 1))) continue;
                push("roof_inner_corner",
                     q.offset(rotGlobal(Direction::SOUTH), 1),
                     (globalRot + 2) & 3);
            }
        }
    }

    // addSmallRoom — direction may be "none" (secret room fallback).
    void addSmallRoom(const Pos& blockPos, int direction,
                      const RoomPool& pool) {
        int r2 = 0;
        std::string s = pool.smallRoom(rng);
        if (direction != static_cast<int>(Direction::EAST)) {
            if (direction == static_cast<int>(Direction::NORTH)) r2 = (r2 + 3) & 3;
            else if (direction == static_cast<int>(Direction::WEST)) r2 = (r2 + 2) & 3;
            else if (direction == static_cast<int>(Direction::SOUTH)) r2 = (r2 + 1) & 3;
            else s = pool.smallSecret(rng);
        }
        Pos p2 = transformPos({1, 0, 0}, 0, r2, 7, 7);
        auto [rx, rz] = rotOffset(p2.x, p2.z, globalRot);
        push(s, {blockPos.x + rx, blockPos.y, blockPos.z + rz},
             (r2 + globalRot) & 3);
    }

    // addMediumRoom — direction = door dir (may be "none"), direction2 =
    // corridor/UP dir.
    void addMediumRoom(const Pos& blockPos, int direction, int direction2,
                       const RoomPool& pool, bool staircase) {
        const auto E = rotGlobal(Direction::EAST);
        const auto S = rotGlobal(Direction::SOUTH);
        const auto W = rotGlobal(Direction::WEST);
        const auto N = rotGlobal(Direction::NORTH);
        const int dE = static_cast<int>(Direction::EAST);
        const int dW = static_cast<int>(Direction::WEST);
        const int dS = static_cast<int>(Direction::SOUTH);
        const int dN = static_cast<int>(Direction::NORTH);
        const int dU = static_cast<int>(Direction::UP);
        const int g = globalRot;
        if (direction2 == dE && direction == dS) {
            push(pool.medFunctional(rng, staircase),
                 blockPos.offset(E, 1), g);
        } else if (direction2 == dE && direction == dN) {
            push(pool.medFunctional(rng, staircase),
                 blockPos.offset(E, 1).offset(S, 6), g, 1);
        } else if (direction2 == dW && direction == dN) {
            push(pool.medFunctional(rng, staircase),
                 blockPos.offset(E, 7).offset(S, 6), (g + 2) & 3);
        } else if (direction2 == dW && direction == dS) {
            push(pool.medFunctional(rng, staircase),
                 blockPos.offset(E, 7), g, 2);
        } else if (direction2 == dS && direction == dE) {
            push(pool.medFunctional(rng, staircase),
                 blockPos.offset(E, 1), (g + 1) & 3, 1);
        } else if (direction2 == dS && direction == dW) {
            push(pool.medFunctional(rng, staircase),
                 blockPos.offset(E, 7), (g + 1) & 3);
        } else if (direction2 == dN && direction == dW) {
            push(pool.medFunctional(rng, staircase),
                 blockPos.offset(E, 7).offset(S, 6), (g + 1) & 3, 2);
        } else if (direction2 == dN && direction == dE) {
            push(pool.medFunctional(rng, staircase),
                 blockPos.offset(E, 1).offset(S, 6), (g + 3) & 3);
        } else if (direction2 == dS && direction == dN) {
            push(pool.medGeneric(rng, staircase),
                 blockPos.offset(E, 1).offset(N, 8), g);
        } else if (direction2 == dN && direction == dS) {
            push(pool.medGeneric(rng, staircase),
                 blockPos.offset(E, 7).offset(S, 14), (g + 2) & 3);
        } else if (direction2 == dW && direction == dE) {
            push(pool.medGeneric(rng, staircase),
                 blockPos.offset(E, 15), (g + 1) & 3);
        } else if (direction2 == dE && direction == dW) {
            push(pool.medGeneric(rng, staircase),
                 blockPos.offset(W, 7).offset(S, 6), (g + 3) & 3);
        } else if (direction2 == dU && direction == dE) {
            push(pool.medSecret(rng),
                 blockPos.offset(E, 15), (g + 1) & 3);
        } else if (direction2 == dU && direction == dS) {
            push(pool.medSecret(rng),
                 blockPos.offset(E, 1).offset(N, 0), g);
        }
    }

    // addBigRoom
    void addBigRoom(const Pos& blockPos, int direction, int direction2,
                    const RoomPool& pool) {
        int i = 0, j = 0;
        int rot = globalRot;
        int mirror = 0;
        const int dE = static_cast<int>(Direction::EAST);
        const int dW = static_cast<int>(Direction::WEST);
        const int dS = static_cast<int>(Direction::SOUTH);
        const int dN = static_cast<int>(Direction::NORTH);
        if (direction2 == dE && direction == dS) {
            i = -7;
        } else if (direction2 == dE && direction == dN) {
            i = -7; j = 6; mirror = 1;
        } else if (direction2 == dN && direction == dE) {
            i = 1; j = 14; rot = (globalRot + 3) & 3;
        } else if (direction2 == dN && direction == dW) {
            i = 7; j = 14; rot = (globalRot + 3) & 3; mirror = 1;
        } else if (direction2 == dS && direction == dW) {
            i = 7; j = -8; rot = (globalRot + 1) & 3;
        } else if (direction2 == dS && direction == dE) {
            i = 1; j = -8; rot = (globalRot + 1) & 3; mirror = 1;
        } else if (direction2 == dW && direction == dN) {
            i = 15; j = 6; rot = (globalRot + 2) & 3;
        } else if (direction2 == dW && direction == dS) {
            i = 15; mirror = 2;
        }
        Pos p = blockPos.offset(rotGlobal(Direction::EAST), i)
                   .offset(rotGlobal(Direction::SOUTH), j);
        push(pool.bigRoom(rng), p, rot, mirror);
    }

    void addBigSecretRoom(const Pos& blockPos, const RoomPool& pool) {
        push(pool.bigSecret(rng),
             blockPos.offset(rotGlobal(Direction::EAST), 1), globalRot);
    }

    // LayoutGenerator.generate
    void generate(const Pos& pos, const MansionLayoutGen& g) {
        GenPiece gpWall;
        gpWall.rot = globalRot;
        gpWall.pos = pos;
        gpWall.tpl = "wall_flat";
        addEntrance(gpWall);

        GenPiece gpWallUp;
        gpWallUp.pos = gpWall.pos.up(8);   // post-entrance position
        gpWallUp.rot = gpWall.rot;
        gpWallUp.tpl = "wall_window";

        const IntGrid& lv = g.floorPlan;
        const IntGrid& lv2 = g.thirdFloor;

        addRoof(gpWall, lv, Direction::SOUTH, field_15446, field_15445,
                MansionLayoutGen::kAnchorX + 1, MansionLayoutGen::kAnchorZ);
        addRoof(gpWallUp, lv, Direction::SOUTH, field_15446, field_15445,
                MansionLayoutGen::kAnchorX + 1, MansionLayoutGen::kAnchorZ);

        GenPiece gpTop;
        gpTop.pos = gpWall.pos.up(19);     // post-addRoof position
        gpTop.rot = gpWall.rot;
        gpTop.tpl = "wall_window";
        for (int k = 0; k < lv2.sz; ++k) {
            bool done = false;
            for (int l = lv2.sx - 1; l >= 0; --l) {
                if (!isRoomCell(lv2.get(l, k))) continue;
                gpTop.pos = gpTop.pos
                    .offset(rotGlobal(Direction::SOUTH),
                            8 + (k - field_15445) * 8)
                    .offset(rotGlobal(Direction::EAST),
                            (l - field_15446) * 8);
                genStep(gpTop);              // method_15052
                addRoof(gpTop, lv2, Direction::SOUTH, l, k, l, k);
                done = true;
                break;
            }
            if (done) break;
        }

        roofAndWalls(pos.up(16), lv, &lv2);
        roofAndWalls(pos.up(27), lv2, nullptr);

        // --- per-floor corridors, walls and rooms ---
        const RoomPool pools[3] = {RoomPool(0), RoomPool(1), RoomPool(2)};
        const int dN = static_cast<int>(Direction::NORTH);
        const int dE = static_cast<int>(Direction::EAST);
        const int dS = static_cast<int>(Direction::SOUTH);
        const int dW = static_cast<int>(Direction::WEST);
        const int dU = static_cast<int>(Direction::UP);
        const int dNone = -1;
        for (int l = 0; l < 3; ++l) {
            const Pos blockPos = pos.up(8 * l + (l == 2 ? 3 : 0));
            const IntGrid& lv3 = g.roomGrids[l];
            const IntGrid& lv4 = (l == 2) ? lv2 : lv;
            const char* carpetS = (l == 0) ? "carpet_south_1" : "carpet_south_2";
            const char* carpetW = (l == 0) ? "carpet_west_1" : "carpet_west_2";
            for (int m = 0; m < lv4.sz; ++m) {
                for (int n = 0; n < lv4.sx; ++n) {
                    if (lv4.get(n, m) != 1) continue;
                    Pos p = blockPos
                        .offset(rotGlobal(Direction::SOUTH),
                                8 + (m - field_15445) * 8)
                        .offset(rotGlobal(Direction::EAST),
                                (n - field_15446) * 8);
                    push("corridor_floor", p, globalRot);
                    if (lv4.get(n, m - 1) == 1 ||
                        (lv3.get(n, m - 1) & 0x800000) == 0x800000)
                        push("carpet_north",
                             p.offset(rotGlobal(Direction::EAST), 1).up(1),
                             globalRot);
                    if (lv4.get(n + 1, m) == 1 ||
                        (lv3.get(n + 1, m) & 0x800000) == 0x800000)
                        push("carpet_east",
                             p.offset(rotGlobal(Direction::SOUTH), 1)
                              .offset(rotGlobal(Direction::EAST), 5)
                              .up(1),
                             globalRot);
                    if (lv4.get(n, m + 1) == 1 ||
                        (lv3.get(n, m + 1) & 0x800000) == 0x800000)
                        push(carpetS,
                             p.offset(rotGlobal(Direction::SOUTH), 5)
                              .offset(rotGlobal(Direction::WEST), 1),
                             globalRot);
                    if (lv4.get(n - 1, m) != 1 &&
                        (lv3.get(n - 1, m) & 0x800000) != 0x800000) continue;
                    push(carpetW,
                         p.offset(rotGlobal(Direction::WEST), 1)
                          .offset(rotGlobal(Direction::NORTH), 1),
                         globalRot);
                }
            }
            const char* wallT = (l == 0) ? "indoors_wall_1" : "indoors_wall_2";
            const char* doorT = (l == 0) ? "indoors_door_1" : "indoors_door_2";
            std::vector<int> adj;
            for (int o = 0; o < lv4.sz; ++o) {
                for (int p = 0; p < lv4.sx; ++p) {
                    const int cell = lv4.get(p, o);
                    bool secret3 = (l == 2 && cell == 3);
                    if (cell != 2 && !secret3) continue;
                    const int q = lv3.get(p, o);
                    const int r = q & 0xF0000;
                    const int s = q & 0xFFFF;
                    secret3 = secret3 && (q & 0x800000) == 0x800000;
                    adj.clear();
                    if ((q & 0x200000) == 0x200000) {
                        for (Direction d : kJavaHorizontal) {
                            if (lv4.get(p + offX(d), o + offZ(d)) == 1)
                                adj.push_back(static_cast<int>(d));
                        }
                    }
                    int dir2 = dNone;
                    if (!adj.empty())
                        dir2 = adj[static_cast<std::size_t>(
                            rng.nextInt(static_cast<int>(adj.size())))];
                    else if ((q & 0x100000) == 0x100000)
                        dir2 = dU;
                    Pos p3 = blockPos
                        .offset(rotGlobal(Direction::SOUTH),
                                8 + (o - field_15445) * 8)
                        .offset(rotGlobal(Direction::EAST),
                                -1 + (p - field_15446) * 8);
                    if (isRoomCell(lv4.get(p - 1, o)) &&
                        !g.roomIdMatches(p - 1, o, l, s))
                        push(dir2 == dW ? doorT : wallT, p3, globalRot);
                    if (lv4.get(p + 1, o) == 1 && !secret3) {
                        Pos q4 = p3.offset(rotGlobal(Direction::EAST), 8);
                        push(dir2 == dE ? doorT : wallT, q4, globalRot);
                    }
                    if (isRoomCell(lv4.get(p, o + 1)) &&
                        !g.roomIdMatches(p, o + 1, l, s)) {
                        Pos q4 = p3.offset(rotGlobal(Direction::SOUTH), 7)
                                    .offset(rotGlobal(Direction::EAST), 7);
                        push(dir2 == dS ? doorT : wallT, q4,
                             (globalRot + 1) & 3);
                    }
                    if (lv4.get(p, o - 1) == 1 && !secret3) {
                        Pos q4 = p3.offset(rotGlobal(Direction::NORTH), 1)
                                    .offset(rotGlobal(Direction::EAST), 7);
                        push(dir2 == dN ? doorT : wallT, q4,
                             (globalRot + 1) & 3);
                    }
                    if (r == 65536) {
                        addSmallRoom(p3, dir2 == dNone ? dU : dir2, pools[l]);
                        continue;
                    }
                    if (r == 131072 && dir2 != dNone) {
                        Direction dir3;
                        const bool found =
                            g.findDoorDir(p, o, l, s, dir3);
                        const bool stairs = (q & 0x400000) == 0x400000;
                        if (found)
                            addMediumRoom(p3, static_cast<int>(dir3), dir2,
                                          pools[l], stairs);
                        continue;
                    }
                    if (r == 262144 && dir2 != dNone && dir2 != dU) {
                        Direction dir3 =
                            DirectionUtils::rotateClockwise(
                                static_cast<Direction>(dir2));
                        if (!g.roomIdMatches(
                                p + offX(dir3), o + offZ(dir3), l, s))
                            dir3 = DirectionUtils::getOpposite(dir3);
                        addBigRoom(p3, static_cast<int>(dir3), dir2,
                                   pools[l]);
                        continue;
                    }
                    if (r == 262144 && dir2 == dU)
                        addBigSecretRoom(p3, pools[l]);
                }
            }
        }
    }
};

} // namespace

namespace {

constexpr std::int64_t kMansionSalt = 0x4D414E53494F4EULL; // "MANSION"

// Java Start.initialize's terrain sample for a given rotation: the lowest
// of the four ±5-block corner surface heights, or INT_MAX when none are
// valid. Callers reject when the result is < 60.
int mansionCornerMinY(std::int64_t worldSeed, int startWorldX,
                      int startWorldZ, int rot) {
    int i = 5, j = 5;
    if (rot == 1) i = -5;
    else if (rot == 2) { i = -5; j = -5; }
    else if (rot == 3) j = -5;
    const int kx = startWorldX + 7;
    const int kz = startWorldZ + 7;
    int q = std::numeric_limits<int>::max();
    for (const auto [ox, oz] : {std::pair{0, 0}, {0, j}, {i, 0}, {i, j}}) {
        const int gy = world::ChunkSerializer::surfaceYAfterCavesSolid(
            worldSeed, kx + ox, kz + oz);
        if (gy >= 0 && gy < q) q = gy;
    }
    return q;
}

} // namespace

bool WoodlandMansionGenerator::startHeightValid(std::int64_t worldSeed,
                                              int startWorldX,
                                              int startWorldZ) {
    ::Random rng = TemplateFeature::structureRandom(
        worldSeed, startWorldX, startWorldZ, kMansionSalt);
    const int q = mansionCornerMinY(worldSeed, startWorldX, startWorldZ,
                                    rng.nextInt(4));
    return q != std::numeric_limits<int>::max() && q >= 60;
}

// ---------------------------------------------------------------------------
// Feature entry — Java WoodlandMansionFeature.Start.initialize +
// WoodlandMansionGenerator.addPieces + Start.generateStructure.
// ---------------------------------------------------------------------------
void WoodlandMansionGenerator::generate(StructureContext& context) {
    TemplateFeature::forEachStart(
        context,
        /*spacing*/ 80, /*separation*/ 20, /*seedModifier*/ 10387319,
        /*scanChunks*/ 8,
        [&](int wx, int wz) {
            const auto& b = context.biomeAt(wx, wz);
            return b.name == "dark_forest" || b.name == "dark_forest_hills";
        },
        [&](int startWorldX, int startWorldZ) {
            ::Random rng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ, kMansionSalt);

            // Start.initialize: random BlockRotation, then the lowest of
            // the four ±5-block corner surface heights; reject below y=60.
            const int rot = rng.nextInt(4);
            const int q = mansionCornerMinY(context.worldSeed, startWorldX,
                                            startWorldZ, rot);
            if (q == std::numeric_limits<int>::max() || q < 60) return;

            const Pos origin{startWorldX + 8, q + 1, startWorldZ + 8};

            MansionLayoutGen layout(rng);
            std::vector<PieceDef> pieces;
            MansionBuilder builder(rng, rot, pieces);
            builder.generate(origin, layout);

            // Block access helpers (chunk-local volume).
            auto inBounds = [&](int wx, int wy, int wz) {
                const int lx = wx - context.originX;
                const int lz = wz - context.originZ;
                return lx >= 0 && lx < context.width && lz >= 0 &&
                       lz < context.depth && wy >= context.minY &&
                       wy < context.minY + context.height;
            };
            auto getBlock = [&](int wx, int wy, int wz) -> int {
                if (!inBounds(wx, wy, wz)) return 0;
                return context.blocks[
                    (static_cast<std::size_t>(wy - context.minY) *
                         context.depth + (wz - context.originZ)) *
                        context.width + (wx - context.originX)];
            };
            auto setBlock = [&](int wx, int wy, int wz, int id) {
                if (!inBounds(wx, wy, wz)) return;
                context.blocks[
                    (static_cast<std::size_t>(wy - context.minY) *
                         context.depth + (wz - context.originZ)) *
                        context.width + (wx - context.originX)] =
                    static_cast<std::uint16_t>(id);
            };

            // Piece.handleMetadata: chest markers place a facing chest with
            // the woodland mansion loot table; Mage/Warrior spawn an
            // evoker/vindicator and clear the marker block.
            auto onMeta = [&](int wx, int wy, int wz, int prot,
                              const std::string& meta) {
                if (meta.rfind("Chest", 0) == 0) {
                    Direction fd = Direction::NORTH;
                    if (meta == "ChestWest") fd = rotDir(Direction::WEST, prot);
                    else if (meta == "ChestEast")
                        fd = rotDir(Direction::EAST, prot);
                    else if (meta == "ChestSouth")
                        fd = rotDir(Direction::SOUTH, prot);
                    else if (meta == "ChestNorth")
                        fd = rotDir(Direction::NORTH, prot);
                    const int chestId = static_cast<int>(block::Blocks::stateId(
                        "chest",
                        {{"facing", facingName(fd)}}));
                    setBlock(wx, wy, wz, chestId);
                    ChestLoot::record(context.dimension, wx, wy, wz,
                                      "chests/woodland_mansion",
                                      context.worldSeed);
                    return;
                }
                const char* type = nullptr;
                if (meta == "Mage") type = "minecraft:evoker";
                else if (meta == "Warrior") type = "minecraft:vindicator";
                if (!type) return;
                world::PendingEntitySpawn spawn;
                spawn.dimension = context.dimension;
                spawn.x = wx + 0.5;
                spawn.y = wy;
                spawn.z = wz + 0.5;
                spawn.type = type;
                world::recordStructureEntitySpawn(spawn);
                setBlock(wx, wy, wz, 0);
            };

            // Stamp every piece (Java origin-anchored placement, mirror +
            // rotation, templates carve air like Java's default placement)
            // and record each piece's world AABB for the cobble pass.
            struct Aabb { int x0, y0, z0, x1, y1, z1; };
            std::vector<Aabb> pieceBoxes;
            int boundMinY = std::numeric_limits<int>::max();
            for (const auto& pc : pieces) {
                auto tpl = TemplateFeature::loadTemplate(
                    "woodland_mansion/" + pc.tpl + ".nbt");
                if (!tpl) continue;
                tpl->placeAnchored(context, pc.pos.x, pc.pos.y, pc.pos.z,
                                   pc.rot, 0, /*carveAir*/ true, onMeta,
                                   pc.mirror);
                // AABB: transform footprint corners (mirror then rotation
                // about the origin) and offset by the piece position.
                const int sx = tpl->sizeX, sy = tpl->sizeY, sz = tpl->sizeZ;
                Aabb b{std::numeric_limits<int>::max(),
                       std::numeric_limits<int>::max(),
                       std::numeric_limits<int>::max(),
                       std::numeric_limits<int>::min(),
                       std::numeric_limits<int>::min(),
                       std::numeric_limits<int>::min()};
                for (int cy = 0; cy <= sy; cy += std::max(1, sy)) {
                    for (const auto [cx, cz] :
                         {std::pair{0, 0}, {sx, 0}, {0, sz}, {sx, sz}}) {
                        int ox = cx, oz = cz;
                        if (pc.mirror == 1) oz = -oz;
                        else if (pc.mirror == 2) ox = -ox;
                        auto [rx, rz] = rotOffset(ox, oz, pc.rot);
                        const int wx = pc.pos.x + rx;
                        const int wy = pc.pos.y + cy;
                        const int wz = pc.pos.z + rz;
                        b.x0 = std::min(b.x0, wx); b.x1 = std::max(b.x1, wx);
                        b.y0 = std::min(b.y0, wy); b.y1 = std::max(b.y1, wy);
                        b.z0 = std::min(b.z0, wz); b.z1 = std::max(b.z1, wz);
                    }
                }
                pieceBoxes.push_back(b);
                boundMinY = std::min(boundMinY, b.y0);
            }
            if (pieceBoxes.empty()) return;

            // Start.generateStructure: for every column of this chunk whose
            // floor-level block is solid and inside a piece box, fill
            // air/liquid below down to y=2 with cobblestone.
            const int cobble =
                static_cast<int>(block::Blocks::getId("cobblestone"));
            const int water = static_cast<int>(block::BlockId::WATER);
            const int lava = static_cast<int>(block::BlockId::LAVA);
            const int wx0 = context.originX;
            const int wx1 = context.originX + context.width - 1;
            const int wz0 = context.originZ;
            const int wz1 = context.originZ + context.depth - 1;
            for (int wx = wx0; wx <= wx1; ++wx) {
                for (int wz = wz0; wz <= wz1; ++wz) {
                    if (getBlock(wx, boundMinY, wz) == 0) continue;
                    bool inPiece = false;
                    for (const auto& b : pieceBoxes) {
                        if (wx >= b.x0 && wx <= b.x1 && wz >= b.z0 &&
                            wz <= b.z1 && boundMinY >= b.y0 &&
                            boundMinY <= b.y1) {
                            inPiece = true;
                            break;
                        }
                    }
                    if (!inPiece) continue;
                    for (int wy = boundMinY - 1; wy > 1; --wy) {
                        const int blk = getBlock(wx, wy, wz);
                        if (blk != 0 && blk != water && blk != lava) break;
                        setBlock(wx, wy, wz, cobble);
                    }
                }
            }
        },
        /*averagePairs*/ true);
}

} // namespace world::structure
