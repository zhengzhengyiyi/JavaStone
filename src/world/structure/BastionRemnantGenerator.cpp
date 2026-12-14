#include "world/structure/BastionRemnantGenerator.h"

#include "world/structure/BastionPools.h"
#include "world/structure/StructureTemplate.h"
#include "world/structure/TemplateFeature.h"
#include "world/ChestLoot.h"
#include "world/StructureEntitySpawns.h"
#include "world/gen/ChunkRandom.h"
#include "block/Blocks.h"
#include "block/BlockClass.h"
#include "util/math/BlockPos.h"
#include "util/math/Box.h"
#include "util/math/Direction.h"
#include "util/Random.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <memory>
#include <string>
#include <vector>

namespace world::structure {
namespace {

using bastion::Pool;
using bastion::PoolElement;
using bastion::Processor;
using bastion::ProcessorRule;
using bastion::RuleTest;

using Math::BlockPos;
using util::math::Direction;
using util::math::DirectionUtils;

// ------------------------------------------------------------------
// Java Random helpers
// ------------------------------------------------------------------

// MathHelper.hashCode(Vec3i) — 64-bit mix used to seed per-block
// processor randoms and palette picks.
std::int64_t javaHashCode(int x, int y, int z) {
    std::int64_t l = (static_cast<std::int64_t>(x) * 3129871) ^
                     (static_cast<std::int64_t>(z) * 116129781) ^
                     static_cast<std::int64_t>(y);
    l = l * l * 42317861LL + l * 11LL;
    return l >> 16;
}

// Collections.shuffle / ObjectArrays.shuffle — identical Fisher-Yates
// bound sequence: i = n..2, j = nextInt(i), swap(i-1, j).
template <typename T>
void javaShuffle(std::vector<T>& v, Random& rng) {
    for (int i = static_cast<int>(v.size()); i > 1; --i) {
        const int j = rng.nextInt(i);
        std::swap(v[static_cast<std::size_t>(i - 1)], v[static_cast<std::size_t>(j)]);
    }
}

// BlockRotation.randomRotationOrder — shuffle of [NONE, CW90, CW180, CCW90].
std::vector<int> randomRotationOrder(Random& rng) {
    std::vector<int> order = {0, 1, 2, 3};
    javaShuffle(order, rng);
    return order;
}

// Structure.transformAround(pos, mirror=NONE, rotation, pivot=ORIGIN).
// Returns the rotated local offset; caller adds the piece position.
void transformLocal(int x, int y, int z, int rot, int& ox, int& oy, int& oz) {
    switch (((rot % 4) + 4) % 4) {
        case 1: ox = -z; oy = y; oz = x; break;   // CLOCKWISE_90
        case 2: ox = -x; oy = y; oz = -z; break;  // CLOCKWISE_180
        case 3: ox = z;  oy = y; oz = -x; break;  // COUNTERCLOCKWISE_90
        default: ox = x; oy = y; oz = z; break;
    }
}

// Structure.transformAround(Vec3d, NONE, rotation, ORIGIN) — the +1
// offsets are Java's block-centre convention for fractional coords.
void transformLocalDouble(double x, double y, double z, int rot,
                          double& ox, double& oy, double& oz) {
    switch (((rot % 4) + 4) % 4) {
        case 1: ox = 1.0 - z; oy = y; oz = x; break;
        case 2: ox = 1.0 - x; oy = y; oz = 1.0 - z; break;
        case 3: ox = z;      oy = y; oz = 1.0 - x; break;
        default: ox = x; oy = y; oz = z; break;
    }
}

// DirectionTransformation.map for the Y-axis BlockRotations — this is
// what JigsawBlock.rotate uses (mapJigsawOrientation), NOT
// BlockRotation.rotate(Direction) which spins the other way.
//   CW90  (ROT_90_Y_POS): N->W S->E W->S E->N, Y fixed
//   CW180 (ROT_180_FACE_XZ): horizontal opposite, Y fixed
//   CCW90 (ROT_90_Y_NEG): N->E S->W E->S W->N, Y fixed
int mapJigsawDirection(int dir, int rot) {
    static const int cw90[6]  = {0, 1, 4, 5, 2, 3}; // D U N S W E -> D U W E N S
    static const int ccw90[6] = {0, 1, 5, 4, 3, 2}; // D U N S W E -> D U E W S N
    switch (((rot % 4) + 4) % 4) {
        case 1:  return cw90[dir];
        case 2:  return dir == 0 ? 1 : dir == 1 ? 0
                       : dir == 2 ? 3 : dir == 3 ? 2
                       : dir == 4 ? 5 : 4;
        case 3:  return ccw90[dir];
        default: return dir;
    }
}

int oppositeDirection(int dir) {
    switch (dir) {
        case 0: return 1;
        case 1: return 0;
        case 2: return 3;
        case 3: return 2;
        case 4: return 5;
        default: return 4;
    }
}

// ------------------------------------------------------------------
// Element / piece model
// ------------------------------------------------------------------

struct Element {
    const PoolElement* def = nullptr;   // nullptr -> EmptyPoolElement
    std::shared_ptr<StructureTemplate> tpl;
    std::string processorKey;
};

struct JigsawInfo {
    BlockPos pos;          // world pos for pieces, ORIGIN-relative for candidates
    int facing = -1;       // Direction ordinal (already rotated)
    int rotation = -1;     // Direction ordinal (already rotated)
    std::string name, target, pool, finalState, joint;
};

struct Piece {
    Element elem;
    BlockPos pos;
    int groundLevelDelta = 1;
    int rotation = 0;
    Math::BlockBox box;

    void translate(int dx, int dy, int dz) {
        pos = BlockPos(pos.getX() + dx, pos.getY() + dy, pos.getZ() + dz);
        box.minX += dx; box.minY += dy; box.minZ += dz;
        box.maxX += dx; box.maxY += dy; box.maxZ += dz;
    }
};

// Double-precision box with exclusive max (Java Box semantics).
struct DBox {
    double minX, minY, minZ, maxX, maxY, maxZ;
};

DBox blockBoxToDBox(const Math::BlockBox& b) {
    return {static_cast<double>(b.minX), static_cast<double>(b.minY),
            static_cast<double>(b.minZ), static_cast<double>(b.maxX) + 1.0,
            static_cast<double>(b.maxY) + 1.0, static_cast<double>(b.maxZ) + 1.0};
}

// Collision shape = bound region minus a growing list of obstacle
// boxes (Java's VoxelShape combine ONLY_FIRST subtraction). A candidate
// is rejected when its 0.25-contracted box is not fully inside the
// bound or intersects any obstacle.
struct CollisionShape {
    DBox bound;
    std::vector<DBox> obstacles;
};

bool collisionHit(const CollisionShape& shape, const Math::BlockBox& candidate) {
    const double cMinX = candidate.minX + 0.25, cMinY = candidate.minY + 0.25,
                 cMinZ = candidate.minZ + 0.25;
    const double cMaxX = candidate.maxX + 0.75, cMaxY = candidate.maxY + 0.75,
                 cMaxZ = candidate.maxZ + 0.75;
    if (cMinX < shape.bound.minX || cMinY < shape.bound.minY ||
        cMinZ < shape.bound.minZ || cMaxX > shape.bound.maxX ||
        cMaxY > shape.bound.maxY || cMaxZ > shape.bound.maxZ)
        return true;
    for (const auto& o : shape.obstacles) {
        if (cMinX < o.maxX && cMaxX > o.minX &&
            cMinY < o.maxY && cMaxY > o.minY &&
            cMinZ < o.maxZ && cMaxZ > o.minZ)
            return true;
    }
    return false;
}

// ------------------------------------------------------------------
// Template queries (SinglePoolElement equivalents)
// ------------------------------------------------------------------

std::string stripNamespace(const std::string& id) {
    if (id.rfind("minecraft:", 0) == 0) return id.substr(10);
    return id;
}

Element makeElement(const PoolElement* def) {
    Element e;
    e.def = def;
    if (def) {
        e.processorKey = def->processorKey;
        e.tpl = TemplateFeature::loadTemplate(def->location + ".nbt");
    }
    return e;
}

// Structure.getInfosForBlock(pos, {rotation}, JIGSAW, transformed)
// + Collections.shuffle. `pos` is the piece position (world) or
// BlockPos.ORIGIN for candidate evaluation.
std::vector<JigsawInfo> jigsawInfos(const Element& elem, const BlockPos& pos,
                                    int rotation, Random& rng) {
    std::vector<JigsawInfo> out;
    if (!elem.tpl) return out;
    const int rot = ((rotation % 4) + 4) % 4;
    for (const auto& e : elem.tpl->entries) {
        if (!e.isJigsaw) continue;
        JigsawInfo info;
        int ox, oy, oz;
        transformLocal(e.x, e.y, e.z, rot, ox, oy, oz);
        info.pos = BlockPos(pos.getX() + ox, pos.getY() + oy, pos.getZ() + oz);
        info.facing = e.jigsawFacing >= 0 ? mapJigsawDirection(e.jigsawFacing, rot) : -1;
        info.rotation = e.jigsawRotation >= 0 ? mapJigsawDirection(e.jigsawRotation, rot) : -1;
        info.name = e.jigsawName;
        info.target = e.jigsawTarget;
        info.pool = e.jigsawPool;
        info.finalState = e.jigsawFinalState;
        info.joint = e.jigsawJoint;
        out.push_back(std::move(info));
    }
    javaShuffle(out, rng);
    return out;
}

// Structure.calculateBoundingBox(placementData{rotation}, pos) —
// method_27267 with pivot ORIGIN and mirror NONE.
Math::BlockBox elementBoundingBox(const Element& elem, const BlockPos& pos,
                                  int rotation) {
    Math::BlockBox box{0, 0, 0, -1, -1, -1}; // BlockBox.empty()
    if (!elem.tpl) return box;
    int sx = elem.tpl->sizeX, sy = elem.tpl->sizeY, sz = elem.tpl->sizeZ;
    const int rot = ((rotation % 4) + 4) % 4;
    int rx = sx, rz = sz;
    if (rot == 1 || rot == 3) std::swap(rx, rz);
    const int k = rx - 1, l = sy - 1, m = rz - 1;
    switch (rot) {
        case 1: box = Math::BlockBox{-k, 0, 0, 0, l, m}; break;      // CW90
        case 2: box = Math::BlockBox{-k, 0, -m, 0, l, 0}; break;     // CW180
        case 3: box = Math::BlockBox{0, 0, -m, k, l, 0}; break;      // CCW90
        default: box = Math::BlockBox{0, 0, 0, k, l, m}; break;
    }
    box.minX += pos.getX(); box.minY += pos.getY(); box.minZ += pos.getZ();
    box.maxX += pos.getX(); box.maxY += pos.getY(); box.maxZ += pos.getZ();
    return box;
}

// Pool.getRandomElement — elements are weight-expanded.
const PoolElement* randomElement(const Pool* pool, Random& rng) {
    if (!pool || pool->elements.empty()) return nullptr;
    return &pool->elements[static_cast<std::size_t>(rng.nextInt(
        static_cast<int>(pool->elements.size())))];
}

// Pool.getElementIndicesInRandomOrder — shuffled copy of expanded list.
std::vector<const PoolElement*> elementsInRandomOrder(const Pool* pool,
                                                    Random& rng) {
    std::vector<const PoolElement*> out;
    if (!pool) return out;
    out.reserve(pool->elements.size());
    for (const auto& e : pool->elements) out.push_back(&e);
    javaShuffle(out, rng);
    return out;
}

bool blockBoxContains(const Math::BlockBox& box, const BlockPos& pos) {
    return pos.getX() >= box.minX && pos.getX() <= box.maxX &&
           pos.getY() >= box.minY && pos.getY() <= box.maxY &&
           pos.getZ() >= box.minZ && pos.getZ() <= box.maxZ;
}

// JigsawBlock.attachmentMatches(info1, info2)
bool attachmentMatches(const JigsawInfo& a, const JigsawInfo& b) {
    if (a.facing < 0 || b.facing < 0) return false;
    if (a.facing != oppositeDirection(b.facing)) return false;
    // joint: explicit tag wins; absent -> ALIGNED for horizontal
    // facings, ROLLABLE otherwise (Java JigsawBlockEntity.Joint).
    const bool horizontal = a.facing != 0 && a.facing != 1;
    const bool rollable = a.joint.empty()
        ? !horizontal
        : a.joint == "rollable";
    if (!rollable && a.rotation != b.rotation) return false;
    return a.target == b.name;
}

// ------------------------------------------------------------------
// StructurePoolGenerator (Java inner class)
// ------------------------------------------------------------------

struct QueueEntry {
    Piece piece;
    std::shared_ptr<CollisionShape> collision;
    int currentSize;
};

void generatePiece(Piece& piece, std::shared_ptr<CollisionShape> collision,
                   int currentSize, int maxSize, Random& rng,
                   std::deque<QueueEntry>& queue,
                   std::vector<Piece>& pieces) {
    const int i = piece.box.minY;
    // Lazily-created collision scope for jigsaws whose attach point is
    // inside the piece's own box (Java mutableObject2).
    std::shared_ptr<CollisionShape> insideCollision;

    auto jigsaws = jigsawInfos(piece.elem, piece.pos, piece.rotation, rng);
    for (const auto& jigsaw : jigsaws) {
        const int facing = jigsaw.facing;
        if (facing < 0) continue;
        const int ox = DirectionUtils::getOffsetX(static_cast<Direction>(facing));
        const int oy = DirectionUtils::getOffsetY(static_cast<Direction>(facing));
        const int oz = DirectionUtils::getOffsetZ(static_cast<Direction>(facing));
        const BlockPos attachPos(jigsaw.pos.getX() + ox,
                                 jigsaw.pos.getY() + oy,
                                 jigsaw.pos.getZ() + oz);
        const int j = jigsaw.pos.getY() - i;

        const Pool* pool = bastion::BastionPools::get(jigsaw.pool);
        const Pool* terminatorPool =
            pool ? bastion::BastionPools::get(pool->fallback) : nullptr;
        // Java: INVALID pool, or empty non-EMPTY pool -> skip jigsaw.
        if (!pool || (pool->elements.empty() && pool->id != "empty"))
            continue;

        const bool inside = blockBoxContains(piece.box, attachPos);
        std::shared_ptr<CollisionShape>& active =
            inside ? insideCollision : collision;
        if (inside && !insideCollision) {
            insideCollision = std::make_shared<CollisionShape>();
            insideCollision->bound = blockBoxToDBox(piece.box);
        }
        const int minY = i; // propagated but unused (Java parity)
        (void)minY;

        std::vector<const PoolElement*> candidates;
        if (currentSize != maxSize)
            candidates = elementsInRandomOrder(pool, rng);
        {
            auto term = elementsInRandomOrder(terminatorPool, rng);
            candidates.insert(candidates.end(), term.begin(), term.end());
        }

        bool advanced = false;
        for (const PoolElement* elemDef : candidates) {
            if (!elemDef) continue; // EmptyPoolElement stops iteration
            Element elem2 = makeElement(elemDef);
            for (int rot2 : randomRotationOrder(rng)) {
                auto infos2 = jigsawInfos(elem2, BlockPos::ORIGIN, rot2, rng);
                const Math::BlockBox box2 =
                    elementBoundingBox(elem2, BlockPos::ORIGIN, rot2);
                (void)box2;
                for (const auto& info2 : infos2) {
                    if (!attachmentMatches(jigsaw, info2)) continue;

                    // blockPos5 = attachPos - info2.pos
                    const int px5 = attachPos.getX() - info2.pos.getX();
                    const int py5 = attachPos.getY() - info2.pos.getY();
                    const int pz5 = attachPos.getZ() - info2.pos.getZ();
                    Math::BlockBox box3 = elementBoundingBox(
                        elem2, BlockPos(px5, py5, pz5), rot2);
                    const int n = box3.minY;
                    const int o = info2.pos.getY();
                    const int p = j - o + oy;
                    // All bastion pools are RIGID -> q = i + p always.
                    const int q = i + p;
                    const int r = q - n;
                    box3.minY += r; box3.maxY += r;
                    const BlockPos pos6(px5, py5 + r, pz5);

                    if (collisionHit(*active, box3)) continue;
                    active->obstacles.push_back(blockBoxToDBox(box3));

                    // groundLevelDelta: rigid candidate -> s - p.
                    const int t = piece.groundLevelDelta - p;
                    Piece child;
                    child.elem = elem2;
                    child.pos = pos6;
                    child.groundLevelDelta = t;
                    child.rotation = rot2;
                    child.box = box3;
                    pieces.push_back(child);
                    // Java: currentSize+1 > maxSize skips queueing but
                    // still continues to the next jigsaw.
                    if (currentSize + 1 <= maxSize) {
                        queue.push_back(QueueEntry{child, active, currentSize + 1});
                    }
                    advanced = true;
                    goto nextJigsaw;
                }
            }
        }
    nextJigsaw:
        (void)advanced;
    }
}

// ------------------------------------------------------------------
// Stamping (Structure.place equivalent)
// ------------------------------------------------------------------

struct ChunkBox {
    int minX, minY, minZ, maxX, maxY, maxZ; // inclusive
    bool contains(int x, int y, int z) const {
        return x >= minX && x <= maxX && y >= minY && y <= maxY &&
               z >= minZ && z <= maxZ;
    }
};

const char* kStartPools[4] = {
    "bastion/units/base",
    "bastion/hoglin_stable/origin",
    "bastion/treasure/starters",
    "bastion/bridge/start",
};

// RuleTest evaluation. `blockName` is the template palette name for
// input tests; location tests are always_true in bastion data.
bool testRuleTest(const RuleTest& test, const std::string& blockName,
                  Random& rng) {
    switch (test.type) {
        case RuleTest::Type::kAlwaysTrue:
            return true;
        case RuleTest::Type::kRandomBlockMatch:
            return blockName == test.block && rng.nextFloat() < test.chance;
        case RuleTest::Type::kAxisAlignedLinearPos:
            return true; // evaluated via testPosition below
    }
    return true;
}

// AxisAlignedLinearPosRuleTest.test(blockPos, blockPos2, blockPos3, rng)
// — uses (blockPos2 - blockPos3): world pos minus structure centre.
bool testPosition(const RuleTest& test, const BlockPos& worldPos,
                  const BlockPos& centre, Random& rng) {
    if (test.type != RuleTest::Type::kAxisAlignedLinearPos) return true;
    const int dx = worldPos.getX() - centre.getX();
    const int dy = worldPos.getY() - centre.getY();
    const int dz = worldPos.getZ() - centre.getZ();
    const double dist =
        test.axis == 0 ? std::abs(dx) : test.axis == 2 ? std::abs(dz)
                                                      : std::abs(dy);
    const double progress =
        (dist - test.minDistance) / static_cast<double>(test.maxDistance -
                                                         test.minDistance);
    const double clamped = progress < 0.0 ? 0.0 : progress > 1.0 ? 1.0 : progress;
    const double chance = test.minChance +
        clamped * (test.maxChance - test.minChance);
    return static_cast<double>(rng.nextFloat()) <= chance;
}

std::string defaultStateName(const std::string& raw) {
    // Java BlockArgumentParser accepts "minecraft:foo" and blockstate
    // strings; bastion final_state values are plain ids.
    std::string name = raw;
    const auto bracket = name.find_first_of("[ ");
    if (bracket != std::string::npos) name = name.substr(0, bracket);
    return name;
}

void stampPiece(const Piece& piece, StructureContext& context,
                const ChunkBox& chunkBox, const BlockPos& centre,
                Random& placementRng) {
    const StructureTemplate* tpl = piece.elem.tpl.get();
    if (!tpl || tpl->entries.empty()) return;

    // Structure.getRandomBlockInfos: palette pick via
    // new Random(MathHelper.hashCode(pos)).nextInt(count).
    int paletteIndex = 0;
    if (tpl->paletteCount > 1) {
        Random paletteRng(javaHashCode(piece.pos.getX(), piece.pos.getY(),
                                       piece.pos.getZ()));
        paletteIndex = paletteRng.nextInt(tpl->paletteCount);
    }
    if (paletteIndex < 0 || paletteIndex >= tpl->paletteCount) paletteIndex = 0;
    static const std::vector<std::string> kNoNames;
    const auto& palNames =
        (!tpl->paletteNames.empty() &&
         paletteIndex < static_cast<int>(tpl->paletteNames.size()))
            ? tpl->paletteNames[static_cast<std::size_t>(paletteIndex)]
            : kNoNames;
    static const std::vector<block::Properties> kNoProps;
    const auto& palProps =
        (!tpl->paletteProps.empty() &&
         paletteIndex < static_cast<int>(tpl->paletteProps.size()))
            ? tpl->paletteProps[static_cast<std::size_t>(paletteIndex)]
            : kNoProps;

    const auto* procs = piece.elem.processorKey.empty()
        ? nullptr
        : bastion::BastionPools::processors(piece.elem.processorKey);

    const int minLX = 0, maxLX = context.width - 1;
    const int minLZ = 0, maxLZ = context.depth - 1;
    const int minLY = context.minY, maxLY = context.minY + context.height - 1;

    for (const auto& e : tpl->entries) {
        int ox, oy, oz;
        transformLocal(e.x, e.y, e.z, piece.rotation, ox, oy, oz);
        const int wx = piece.pos.getX() + ox;
        const int wy = piece.pos.getY() + oy;
        const int wz = piece.pos.getZ() + oz;

        const std::string palName =
            (!palNames.empty() && e.state < palNames.size())
                ? palNames[e.state] : "";

        // Processor chain: IGNORE_STRUCTURE_BLOCKS ->
        // JIGSAW_REPLACEMENT -> element RuleStructureProcessors.
        // `stateName`/`stateProps` describe the surviving block state;
        // rotation is applied at write time like Structure.place.
        bool drop = false;
        std::string stateName;
        block::Properties stateProps;
        bool haveState = false;

        if (palName == "minecraft:structure_block") {
            drop = true; // IGNORE_STRUCTURE_BLOCKS
        } else if (e.isJigsaw) {
            // JigsawReplacementStructureProcessor.
            const std::string finalName = defaultStateName(e.jigsawFinalState);
            if (finalName.empty() || finalName == "minecraft:structure_void") {
                drop = true;
            } else {
                stateName = finalName;
                haveState = true;
            }
        } else {
            stateName = palName;
            if (e.state < palProps.size()) stateProps = palProps[e.state];
            haveState = true;
        }

        if (!drop && haveState && procs) {
            // Each RuleStructureProcessor tries its rules in order; the
            // first match replaces the state and the next processor
            // continues on the result (Java Structure.process).
            Random blockRng(javaHashCode(wx, wy, wz));
            for (const auto& proc : *procs) {
                for (const auto& rule : proc.rules) {
                    if (!testRuleTest(rule.input, palName, blockRng)) continue;
                    if (!testRuleTest(rule.location, "", blockRng)) continue;
                    if (rule.hasPosition &&
                        !testPosition(rule.position,
                                      BlockPos(wx, wy, wz), centre, blockRng))
                        continue;
                    stateName = defaultStateName(rule.output);
                    stateProps.clear();
                    break;
                }
            }
        }
        if (drop || !haveState) continue;

        // Structure.place bounding-box filter (the chunk box).
        if (!chunkBox.contains(wx, wy, wz)) continue;

        // Volume bounds (== chunk bounds for our 16x256x16 volumes).
        const int lx = wx - context.originX;
        const int lz = wz - context.originZ;
        if (lx < minLX || lx > maxLX || lz < minLZ || lz > maxLZ ||
            wy < minLY || wy > maxLY) continue;

        std::uint16_t stateId = 0;
        if (!stateName.empty() &&
            stateName != "minecraft:air" &&
            stateName != "minecraft:cave_air" &&
            stateName != "minecraft:void_air" &&
            stateName != "minecraft:structure_void" &&
            block::Blocks::contains(stateName)) {
            if (piece.rotation != 0) {
                const block::BlockClass* cls =
                    block::blockClassFor(stateName);
                if (cls) stateProps = cls->rotate(stateProps, piece.rotation);
            }
            stateId = static_cast<std::uint16_t>(
                block::Blocks::stateId(stateName, stateProps));
        }

        context.blocks[(static_cast<std::size_t>(wy - context.minY) *
                            context.depth + lz) *
                           context.width + lx] = stateId;
        if (!e.lootTable.empty()) {
            ChestLoot::record(context.dimension, wx, wy, wz, e.lootTable,
                            context.worldSeed);
        }
    }

    // spawnEntities: attachment blockPos inside the chunk box gates the
    // spawn; entity pos uses the Vec3d transform (+1 offsets).
    for (const auto& ent : tpl->entities) {
        int bx, by, bz;
        transformLocal(ent.bx, ent.by, ent.bz, piece.rotation, bx, by, bz);
        const int awx = piece.pos.getX() + bx;
        const int awy = piece.pos.getY() + by;
        const int awz = piece.pos.getZ() + bz;
        if (!chunkBox.contains(awx, awy, awz)) continue;
        double ex, ey, ez;
        transformLocalDouble(ent.px, ent.py, ent.pz, piece.rotation,
                             ex, ey, ez);
        world::PendingEntitySpawn spawn;
        spawn.dimension = context.dimension;
        spawn.x = piece.pos.getX() + ex;
        spawn.y = piece.pos.getY() + ey;
        spawn.z = piece.pos.getZ() + ez;
        spawn.type = ent.id;
        spawn.variant = ent.variant;
        world::recordStructureEntitySpawn(spawn);
    }
    (void)placementRng;
}

// ------------------------------------------------------------------
// addPieces (StructurePoolBasedGenerator.addPieces + inner generator)
// ------------------------------------------------------------------

void addPieces(const std::string& startPoolId, int size,
               const BlockPos& pos, std::vector<Piece>& pieces, Random& rng) {
    bastion::BastionPools::initialize();
    const int rotation = rng.nextInt(4); // BlockRotation.random
    const Pool* startPool = bastion::BastionPools::get(startPoolId);
    if (!startPool || startPool->elements.empty()) return;

    const PoolElement* startDef = randomElement(startPool, rng);
    if (!startDef) return;
    Element startElem = makeElement(startDef);

    Piece start;
    start.elem = startElem;
    start.pos = pos;
    start.groundLevelDelta = 1;
    start.rotation = rotation;
    start.box = elementBoundingBox(startElem, pos, rotation);

    // k = pos.y (bl2=false), l = box.minY + groundLevelDelta.
    const int k = pos.getY();
    const int l = start.box.minY + start.groundLevelDelta;
    start.translate(0, k - l, 0);
    pieces.push_back(start);
    if (size <= 0) return;

    const Math::BlockBox& bb = start.box;
    const int cx = (bb.maxX + bb.minX) / 2;
    const int cz = (bb.maxZ + bb.minZ) / 2;
    // Box(i-80, k-80, j-80, i+81, k+81, j+81) exclusive-max.
    CollisionShape root;
    root.bound = {static_cast<double>(cx - 80), static_cast<double>(k - 80),
                  static_cast<double>(cz - 80),
                  static_cast<double>(cx + 81), static_cast<double>(k + 81),
                  static_cast<double>(cz + 81)};
    root.obstacles.push_back(blockBoxToDBox(bb));

    std::deque<QueueEntry> queue;
    queue.push_back(QueueEntry{start, std::make_shared<CollisionShape>(root), 0});

    while (!queue.empty()) {
        QueueEntry entry = queue.front();
        queue.pop_front();
        // pieces vector already holds `entry.piece` (pushed at creation).
        generatePiece(entry.piece, entry.collision, entry.currentSize, size,
                      rng, queue, pieces);
    }
}

} // namespace

bool BastionRemnantGenerator::isStartChunk(std::int64_t worldSeed, int chunkX,
                                           int chunkZ) {
    constexpr int kSpacing = 27, kSeparation = 4, kSalt = 30084232;
    const auto floorDiv = [](int a, int b) {
        return a >= 0 ? a / b : -((-a + b - 1) / b);
    };
    const int rx = floorDiv(chunkX, kSpacing);
    const int rz = floorDiv(chunkZ, kSpacing);
    gen::ChunkRandom random;
    random.setStructureSeed(worldSeed, rx, rz, kSalt);
    const int range = kSpacing - kSeparation;
    const int px = random.nextInt(range);
    const int pz = random.nextInt(range);
    if (rx * kSpacing + px != chunkX || rz * kSpacing + pz != chunkZ)
        return false;
    return random.nextInt(5) >= 2;
}

void BastionRemnantGenerator::generate(StructureContext& context) {
    bastion::BastionPools::initialize();

    const int chunkX0 = context.originX / 16;
    const int chunkZ0 = context.originZ / 16;
    const int chunkX1 = (context.originX + context.width - 1) / 16;
    const int chunkZ1 = (context.originZ + context.depth - 1) / 16;

    // Bastion pieces can reach ~150+ blocks from the start chunk; scan
    // a generous window of 27-chunk regions around this volume.
    constexpr int kMarginChunks = 20;
    const int minCX = chunkX0 - kMarginChunks, maxCX = chunkX1 + kMarginChunks;
    const int minCZ = chunkZ0 - kMarginChunks, maxCZ = chunkZ1 + kMarginChunks;
    const auto floorDiv = [](int a, int b) {
        return a >= 0 ? a / b : -((-a + b - 1) / b);
    };

    const ChunkBox chunkBox{context.originX, context.minY, context.originZ,
                            context.originX + context.width - 1,
                            context.minY + context.height - 1,
                            context.originZ + context.depth - 1};

    for (int rx = floorDiv(minCX, 27); rx <= floorDiv(maxCX, 27); ++rx) {
        for (int rz = floorDiv(minCZ, 27); rz <= floorDiv(maxCZ, 27); ++rz) {
            // method_27218: region seed + two nextInt(23) offsets.
            gen::ChunkRandom regionRandom;
            regionRandom.setStructureSeed(context.worldSeed, rx, rz, 30084232);
            const int px = regionRandom.nextInt(23);
            const int pz = regionRandom.nextInt(23);
            const int scx = rx * 27 + px;
            const int scz = rz * 27 + pz;
            if (scx < minCX || scx > maxCX || scz < minCZ || scz > maxCZ)
                continue;
            // shouldStartAt: nextInt(5) >= 2 on the same random.
            if (regionRandom.nextInt(5) < 2) continue;

            // StructureStart.random = ChunkRandom.setCarverSeed.
            gen::ChunkRandom rng;
            rng.setStructureSeed(context.worldSeed, scx, scz);

            // BastionRemnantFeatureConfig.getRandom: possibleConfigs in
            // ImmutableMap insertion order, nextInt(4), size = 60.
            const int cfg = rng.nextInt(4);
            std::vector<Piece> pieces;
            addPieces(kStartPools[cfg], 60,
                      BlockPos(scx * 16, 33, scz * 16), pieces, rng);
            if (pieces.empty()) continue;

            // StructureStart.generateStructure: pos3 = centre of the
            // FIRST child's bounding box at its minY.
            const Math::BlockBox& first = pieces.front().box;
            const BlockPos centre(first.minX + (first.maxX - first.minX + 1) / 2,
                                  first.minY,
                                  first.minZ + (first.maxZ - first.minZ + 1) / 2);

            Random placementRng(0); // LootTableSeed unused by our loot path
            for (const auto& piece : pieces) {
                // Java skips pieces whose box doesn't intersect the
                // chunk box before running any processors.
                if (piece.box.maxX < chunkBox.minX ||
                    piece.box.minX > chunkBox.maxX ||
                    piece.box.maxZ < chunkBox.minZ ||
                    piece.box.minZ > chunkBox.maxZ ||
                    piece.box.maxY < chunkBox.minY ||
                    piece.box.minY > chunkBox.maxY)
                    continue;
                stampPiece(piece, context, chunkBox, centre, placementRng);
            }
        }
    }
}

} // namespace world::structure
