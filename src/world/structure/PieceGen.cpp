#include "world/structure/PieceGen.h"

#include "block/BlockClass.h"
#include "block/Blocks.h"
#include "util/Random.h"
#include "world/ChestLoot.h"
#include "world/ChunkSerializer.h"
#include "world/Heightmap.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <utility>

namespace world::structure {
namespace {

constexpr std::uint16_t AIR_ID = 0; // block::BlockId::AIR

std::unordered_map<std::string, std::string>
parseStateKey(const std::string& key) {
    std::unordered_map<std::string, std::string> props;
    std::size_t pos = 0;
    while (pos < key.size()) {
        const auto semi = key.find(';', pos);
        const auto eq = key.find('=', pos);
        if (eq == std::string::npos) break;
        props.emplace(key.substr(pos, eq - pos),
                      key.substr(eq + 1,
                          semi == std::string::npos
                              ? std::string::npos
                              : semi - eq - 1));
        if (semi == std::string::npos) break;
        pos = semi + 1;
    }
    return props;
}

// Java BlockMirror on horizontal props. LEFT_RIGHT swaps north<->south,
// FRONT_BACK swaps east<->west — applied to the "facing" value and to the
// four boolean connection props (vine, tripwire, wall/fence/pane).
void mirrorProps(std::unordered_map<std::string, std::string>& props,
                 int mirror) {
    if (mirror == 0) return;
    const char* a = mirror == 1 ? "north" : "east";   // LEFT_RIGHT / FRONT_BACK
    const char* b = mirror == 1 ? "south" : "west";
    auto flipDir = [&](const char* from, const char* to) {
        auto it = props.find("facing");
        if (it != props.end() && it->second == from) it->second = to;
        else if (it != props.end() && it->second == to) it->second = from;
    };
    flipDir(a, b);
    // Connection booleans: swap the two affected keys' values, treating a
    // missing key as "false" like Java's property defaults.
    auto swapConn = [&](const char* k1, const char* k2) {
        const std::string s1 = props.count(k1) ? props[k1] : "false";
        const std::string s2 = props.count(k2) ? props[k2] : "false";
        props[k1] = s2;
        props[k2] = s1;
    };
    swapConn(a, b);
}

} // namespace

// ---------------------------------------------------------------------------
// Construction — Java StructurePieceWithDimensions ctor + setOrientation.
// facing: 0=N 1=E 2=S 3=W (Direction.Type.HORIZONTAL order).
// ---------------------------------------------------------------------------
PieceGen::PieceGen(StructureContext& context,
                   int startX, int startY, int startZ,
                   int width, int height, int depth, int facing)
    : c_(context), facing_(facing) {
    // Java setOrientation: SOUTH->LEFT_RIGHT, WEST->LEFT_RIGHT+CW90,
    // EAST->CW90, NORTH->identity.
    switch (facing) {
        case 0: mirror_ = 0; rotation_ = 0; break; // NORTH
        case 1: mirror_ = 0; rotation_ = 1; break; // EAST  -> CW90
        case 2: mirror_ = 1; rotation_ = 0; break; // SOUTH -> LEFT_RIGHT
        case 3: mirror_ = 1; rotation_ = 1; break; // WEST  -> LEFT_RIGHT+CW90
        default: mirror_ = 0; rotation_ = 0; facing_ = -1; break;
    }
    const bool axisZ = (facing == 0 || facing == 2);
    if (axisZ) {
        minX_ = startX; maxX_ = startX + width - 1;
        minZ_ = startZ; maxZ_ = startZ + depth - 1;
    } else {
        // Java swaps width/depth for X-axis facings.
        minX_ = startX; maxX_ = startX + depth - 1;
        minZ_ = startZ; maxZ_ = startZ + width - 1;
    }
    minY_ = startY; maxY_ = startY + height - 1;
}

// ---------------------------------------------------------------------------
// Java StructurePiece.applyX/Y/ZTransform
// ---------------------------------------------------------------------------
int PieceGen::applyX(int i, int j) const {
    if (facing_ < 0) return i;
    switch (facing_) {
        case 0: // NORTH
        case 2: // SOUTH
            return minX_ + i;
        case 3: // WEST
            return maxX_ - j;
        case 1: // EAST
            return minX_ + j;
    }
    return i;
}

int PieceGen::applyY(int i) const {
    if (facing_ < 0) return i;
    return i + minY_;
}

int PieceGen::applyZ(int i, int j) const {
    if (facing_ < 0) return j;
    switch (facing_) {
        case 0: // NORTH
            return maxZ_ - j;
        case 2: // SOUTH
            return minZ_ + j;
        case 1: // EAST
        case 3: // WEST
            return minZ_ + i;
    }
    return j;
}

// ---------------------------------------------------------------------------
// Volume access (world coords)
// ---------------------------------------------------------------------------
bool PieceGen::worldContains(int wx, int wy, int wz) const {
    return wx >= c_.originX && wx < c_.originX + c_.width &&
           wz >= c_.originZ && wz < c_.originZ + c_.depth &&
           wy >= c_.minY && wy < c_.minY + c_.height;
}

std::uint16_t PieceGen::worldGet(int wx, int wy, int wz) const {
    if (!worldContains(wx, wy, wz)) return AIR_ID;
    const int lx = wx - c_.originX;
    const int lz = wz - c_.originZ;
    return c_.blocks[(static_cast<std::size_t>(wy - c_.minY) * c_.depth + lz) *
                     c_.width + lx];
}

void PieceGen::writeWorld(int wx, int wy, int wz, std::uint16_t state) {
    if (!worldContains(wx, wy, wz)) return;
    const int lx = wx - c_.originX;
    const int lz = wz - c_.originZ;
    c_.blocks[(static_cast<std::size_t>(wy - c_.minY) * c_.depth + lz) *
              c_.width + lx] = state;
}

bool PieceGen::worldIsOpaque(int wx, int wy, int wz) const {
    const std::uint16_t id = worldGet(wx, wy, wz);
    if (id == AIR_ID) return false;
    return block::Blocks::fromRawId(id).solid;
}

std::uint16_t PieceGen::getBlockAt(int x, int y, int z) const {
    return worldGet(applyX(x, z), applyY(y), applyZ(x, z));
}

// ---------------------------------------------------------------------------
// Java addBlock: transform -> clip -> mirror -> rotate -> write.
// ---------------------------------------------------------------------------
std::uint16_t PieceGen::transformState(std::uint16_t state) const {
    const std::string key = block::Blocks::stateKeyOf(
        static_cast<block::BlockId>(state));
    if (key.empty() || (mirror_ == 0 && rotation_ == 0)) return state;
    const std::string name = block::Blocks::fromRawId(state).name;
    auto props = parseStateKey(key);
    mirrorProps(props, mirror_);
    if (const block::BlockClass* cls = block::blockClassFor(name))
        props = cls->rotate(props, rotation_);
    return static_cast<std::uint16_t>(block::Blocks::stateId(name, props));
}

void PieceGen::addBlock(int x, int y, int z, std::uint16_t state) {
    const int wx = applyX(x, z);
    const int wy = applyY(y);
    const int wz = applyZ(x, z);
    if (!worldContains(wx, wy, wz)) return;
    writeWorld(wx, wy, wz, transformState(state));
}

// ---------------------------------------------------------------------------
// fill / fillWithOutline / fillDown
// ---------------------------------------------------------------------------
void PieceGen::fill(int minX, int minY, int minZ,
                    int maxX, int maxY, int maxZ) {
    for (int y = minY; y <= maxY; ++y)
        for (int x = minX; x <= maxX; ++x)
            for (int z = minZ; z <= maxZ; ++z)
                addBlock(x, y, z, AIR_ID);
}

void PieceGen::fillOutline(int minX, int minY, int minZ,
                           int maxX, int maxY, int maxZ,
                           std::uint16_t shell, std::uint16_t inside,
                           bool existingOnly) {
    for (int y = minY; y <= maxY; ++y)
        for (int x = minX; x <= maxX; ++x)
            for (int z = minZ; z <= maxZ; ++z) {
                if (existingOnly && getBlockAt(x, y, z) == AIR_ID) continue;
                const bool edge = (y == minY || y == maxY || x == minX ||
                                   x == maxX || z == minZ || z == maxZ);
                addBlock(x, y, z, edge ? shell : inside);
            }
}

void PieceGen::fillOutlineRandom(
        int minX, int minY, int minZ, int maxX, int maxY, int maxZ,
        bool existingOnly, Random& /*rng*/,
        const std::function<std::uint16_t(int, int, int, bool)>& blockFor) {
    for (int y = minY; y <= maxY; ++y)
        for (int x = minX; x <= maxX; ++x)
            for (int z = minZ; z <= maxZ; ++z) {
                if (existingOnly && getBlockAt(x, y, z) == AIR_ID) continue;
                const bool edge = (y == minY || y == maxY || x == minX ||
                                   x == maxX || z == minZ || z == maxZ);
                addBlock(x, y, z, blockFor(x, y, z, edge));
            }
}

void PieceGen::fillDown(std::uint16_t state, int x, int y, int z) {
    const int wx = applyX(x, z);
    const int wz = applyZ(x, z);
    int wy = applyY(y);
    if (!worldContains(wx, wy, wz)) return;
    while (wy > c_.minY) {
        const std::uint16_t cur = worldGet(wx, wy, wz);
        const auto& def = block::Blocks::fromRawId(cur);
        if (cur != AIR_ID && !def.fluid) break;
        writeWorld(wx, wy, wz, transformState(state));
        --wy;
    }
}

// ---------------------------------------------------------------------------
// method_14839 — ground snap. Java averages MOTION_BLOCKING_NO_LEAVES tops
// over the piece footprint (intersected with the generating chunk); we use
// the deterministic per-column cache for the whole footprint so every chunk
// pass agrees on the same hPos.
// ---------------------------------------------------------------------------
bool PieceGen::groundSnap(int i) {
    if (snapped_) return true;
    long long sum = 0;
    int count = 0;
    for (int x = minX_; x <= maxX_; ++x) {
        for (int z = minZ_; z <= maxZ_; ++z) {
            // Java scans columns at y=64 downward via the heightmap; our
            // deterministic column top plays the same role. Java's value
            // is the first air above the top block, so add 1.
            const int top = world::ChunkSerializer::motionBlockingNoLeavesY(
                c_.worldSeed, x, z);
            if (top < c_.minY) continue;
            sum += top + 1;
            ++count;
        }
    }
    if (count == 0) return false;
    const int hPos = static_cast<int>(sum / count);
    // Java: boundingBox.offset(0, hPos - minY + i, 0) shifts both bounds.
    const int delta = hPos - minY_ + i;
    minY_ += delta;
    maxY_ += delta;
    snapped_ = true;
    return true;
}

// ---------------------------------------------------------------------------
// addChest — Java method_14916 facing pick + loot table record.
// ---------------------------------------------------------------------------
bool PieceGen::addChest(int x, int y, int z, const std::string& lootTable) {
    const int wx = applyX(x, z);
    const int wy = applyY(y);
    const int wz = applyZ(x, z);
    if (!worldContains(wx, wy, wz)) return false;
    if (block::Blocks::getName(
            static_cast<block::BlockId>(worldGet(wx, wy, wz)))
            .find("chest") != std::string::npos)
        return false;

    // method_14916: a neighboring chest keeps the default facing; a single
    // opaque neighbor makes the chest face away from it; otherwise the
    // facing walks around until the cell in front isn't opaque.
    // Direction order N,E,S,W with Java getOffsetX/getOffsetZ.
    static const int kDX[4] = {0, 1, 0, -1};
    static const int kDZ[4] = {-1, 0, 1, 0};
    static const char* kFacing[4] = {"north", "east", "south", "west"};
    auto isChest = [&](int nx, int ny, int nz) {
        return block::Blocks::getName(static_cast<block::BlockId>(
            worldGet(nx, ny, nz))).find("chest") != std::string::npos;
    };
    bool chestNeighbor = false;
    int opaqueDir = -1;
    int opaqueCount = 0;
    for (int d = 0; d < 4; ++d) {
        if (isChest(wx + kDX[d], wy, wz + kDZ[d])) { chestNeighbor = true; break; }
        if (worldIsOpaque(wx + kDX[d], wy, wz + kDZ[d])) {
            if (opaqueDir < 0) opaqueDir = d;
            ++opaqueCount;
        }
    }
    int facing;
    if (chestNeighbor) {
        facing = 0; // Java returns the block unchanged (default facing)
    } else if (opaqueCount == 1) {
        facing = (opaqueDir + 2) & 3; // direction.getOpposite()
    } else {
        // Default north; if blocked, turn away, then clockwise, then back.
        facing = 0;
        if (worldIsOpaque(wx + kDX[facing], wy, wz + kDZ[facing])) {
            facing = (facing + 2) & 3;
            if (worldIsOpaque(wx + kDX[facing], wy, wz + kDZ[facing])) {
                facing = (facing + 1) & 3; // rotateYClockwise
                if (worldIsOpaque(wx + kDX[facing], wy, wz + kDZ[facing]))
                    facing = (facing + 2) & 3;
            }
        }
    }

    const std::uint16_t chest = static_cast<std::uint16_t>(block::Blocks::stateId(
        "minecraft:chest",
        {{"facing", kFacing[facing]}, {"waterlogged", "false"}}));
    addBlock(x, y, z, chest);
    ChestLoot::record(c_.dimension, wx, wy, wz, lootTable, c_.worldSeed);
    return true;
}

bool PieceGen::addDispenser(int x, int y, int z, int facingDir,
                            const std::string& lootTable) {
    static const char* kFacing[6] = {"down", "up", "north", "south",
                                     "west", "east"};
    const int wx = applyX(x, z);
    const int wy = applyY(y);
    const int wz = applyZ(x, z);
    if (!worldContains(wx, wy, wz)) return false;
    if (block::Blocks::getName(
            static_cast<block::BlockId>(worldGet(wx, wy, wz)))
            .find("dispenser") != std::string::npos)
        return false;
    const std::uint16_t disp = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:dispenser",
                               {{"facing", kFacing[facingDir & 7]}}));
    addBlock(x, y, z, disp);
    ChestLoot::record(c_.dimension, wx, wy, wz, lootTable, c_.worldSeed);
    return true;
}

} // namespace world::structure
