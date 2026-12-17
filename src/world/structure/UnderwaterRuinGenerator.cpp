#include "world/structure/UnderwaterRuinGenerator.h"

#include "block/Blocks.h"
#include "util/Random.h"
#include "world/ChestLoot.h"
#include "world/ChunkSerializer.h"
#include "world/StructureEntitySpawns.h"
#include "world/structure/TemplateFeature.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace world::structure {
namespace {

constexpr int kChunk = 16;
constexpr int kSpacing = 20;    // StructuresConfig OCEAN_RUIN
constexpr int kSeparation = 8;
constexpr int kSeedModifier = 14357621;
constexpr int kSeaLevel = 63;
constexpr float kLargeProbability = 0.3f;
constexpr float kClusterProbability = 0.9f;

// Java OceanRuinGenerator template tables (Identifier -> file stem).
const char* const kWarmRuins[] = {
    "warm_1", "warm_2", "warm_3", "warm_4",
    "warm_5", "warm_6", "warm_7", "warm_8"};
const char* const kBrickRuins[] = {
    "brick_1", "brick_2", "brick_3", "brick_4",
    "brick_5", "brick_6", "brick_7", "brick_8"};
const char* const kCrackedRuins[] = {
    "cracked_1", "cracked_2", "cracked_3", "cracked_4",
    "cracked_5", "cracked_6", "cracked_7", "cracked_8"};
const char* const kMossyRuins[] = {
    "mossy_1", "mossy_2", "mossy_3", "mossy_4",
    "mossy_5", "mossy_6", "mossy_7", "mossy_8"};
const char* const kBigBrickRuins[] = {
    "big_brick_1", "big_brick_2", "big_brick_3", "big_brick_8"};
const char* const kBigCrackedRuins[] = {
    "big_cracked_1", "big_cracked_2", "big_cracked_3", "big_cracked_8"};
const char* const kBigMossyRuins[] = {
    "big_mossy_1", "big_mossy_2", "big_mossy_3", "big_mossy_8"};
const char* const kBigWarmRuins[] = {
    "big_warm_4", "big_warm_5", "big_warm_6", "big_warm_7"};

// Java OceanRuinFeature.BiomeType — the configured feature picked per
// biome (WARM_OCEAN_RUIN / COLD_OCEAN_RUIN share spacing+salt).
enum class RuinKind { Warm, Cold };

bool oceanBiomeKind(const std::string& name, RuinKind& kind) {
    if (name == "warm_ocean" || name == "lukewarm_ocean" ||
        name == "deep_warm_ocean" || name == "deep_lukewarm_ocean") {
        kind = RuinKind::Warm;
        return true;
    }
    if (name == "ocean" || name == "cold_ocean" || name == "frozen_ocean" ||
        name == "deep_ocean" || name == "deep_cold_ocean" ||
        name == "deep_frozen_ocean") {
        kind = RuinKind::Cold;
        return true;
    }
    return false;
}

std::string templateName(const char* const* table, int index) {
    return std::string("underwater_ruin/") + table[index] + ".nbt";
}

// Java Util.getRandom(array, random).
int pickIndex(::Random& rng, int count) { return rng.nextInt(count); }

// Java MathHelper.nextInt(random, min, max) — inclusive both ends.
int nextIntRange(::Random& rng, int min, int max) {
    if (min >= max) return min;
    return rng.nextInt(max - min + 1) + min;
}

// Java Structure.transformAround(pos, NONE, rotation, ORIGIN) — rotate an
// XZ offset about the origin; rotation ordinals match placeAnchored's
// (1 = CLOCKWISE_90 -> (x,z) => (-z,x), 3 = COUNTERCLOCKWISE_90).
std::pair<int, int> rotateOffset(int x, int z, int rotation) {
    switch (((rotation % 4) + 4) % 4) {
        case 1: return {-z, x};
        case 2: return {-x, -z};
        case 3: return {z, -x};
        default: return {x, z};
    }
}

struct Box2 {
    int minX, maxX, minZ, maxZ;
    static Box2 create(int x1, int z1, int x2, int z2) {
        return {std::min(x1, x2), std::max(x1, x2),
                std::min(z1, z2), std::max(z1, z2)};
    }
    bool intersects(const Box2& o) const {
        return minX <= o.maxX && maxX >= o.minX &&
               minZ <= o.maxZ && maxZ >= o.minZ;
    }
};

struct PendingPiece {
    std::string tpl;
    int x = 0, z = 0;
    int rotation = 0;
    float integrity = 0.8f;
    bool large = false;
};

// Java OceanRuinGenerator.method_14822 — addMain.
void addMain(std::vector<PendingPiece>& pieces, int x, int z, int rotation,
             ::Random& rng, RuinKind kind, bool large, float integrity) {
    if (kind == RuinKind::Warm) {
        const int n = large ? 4 : 8;
        const char* const* table = large ? kBigWarmRuins : kWarmRuins;
        pieces.push_back({templateName(table, pickIndex(rng, n)),
                          x, z, rotation, integrity, large});
    } else {
        const char* const* brick = large ? kBigBrickRuins : kBrickRuins;
        const char* const* cracked = large ? kBigCrackedRuins : kCrackedRuins;
        const char* const* mossy = large ? kBigMossyRuins : kMossyRuins;
        const int n = large ? 4 : 8;
        const int i = pickIndex(rng, n);
        pieces.push_back({templateName(brick, i), x, z, rotation,
                          integrity, large});
        pieces.push_back({templateName(cracked, i), x, z, rotation,
                          0.7f, large});
        pieces.push_back({templateName(mossy, i), x, z, rotation,
                          0.5f, large});
    }
}

// Java OceanRuinGenerator.getRoomPositions.
std::vector<std::pair<int, int>> getRoomPositions(::Random& rng, int x, int z) {
    std::vector<std::pair<int, int>> list;
    list.reserve(8);
    list.emplace_back(x - 16 + nextIntRange(rng, 1, 8), z + 16 + nextIntRange(rng, 1, 7));
    list.emplace_back(x - 16 + nextIntRange(rng, 1, 8), z + nextIntRange(rng, 1, 7));
    list.emplace_back(x - 16 + nextIntRange(rng, 1, 8), z - 16 + nextIntRange(rng, 4, 8));
    list.emplace_back(x + nextIntRange(rng, 1, 7), z + 16 + nextIntRange(rng, 1, 7));
    list.emplace_back(x + nextIntRange(rng, 1, 7), z - 16 + nextIntRange(rng, 4, 6));
    list.emplace_back(x + 16 + nextIntRange(rng, 1, 7), z + 16 + nextIntRange(rng, 3, 8));
    list.emplace_back(x + 16 + nextIntRange(rng, 1, 7), z + nextIntRange(rng, 1, 7));
    list.emplace_back(x + 16 + nextIntRange(rng, 1, 7), z - 16 + nextIntRange(rng, 4, 8));
    return list;
}

// Java OceanRuinGenerator.method_14825 — addCluster. `rng` must be the
// same stream addPieces used (rotation + main already consumed).
void addCluster(std::vector<PendingPiece>& pieces, ::Random& rng,
                int rotation, int posX, int posZ, RuinKind kind) {
    const auto corner = rotateOffset(15, 15, rotation);
    const int farX = posX + corner.first;
    const int farZ = posZ + corner.second;
    const Box2 mainBox = Box2::create(posX, posZ, farX, farZ);
    const int minX = mainBox.minX, minZ = mainBox.minZ;

    auto rooms = getRoomPositions(rng, minX, minZ);
    const int attempts = nextIntRange(rng, 4, 8);
    for (int l = 0; l < attempts && !rooms.empty(); ++l) {
        const int idx = rng.nextInt(static_cast<int>(rooms.size()));
        const auto room = rooms[idx];
        rooms.erase(rooms.begin() + idx);
        const int roomRot = rng.nextInt(4);
        const auto corner2 = rotateOffset(5, 6, roomRot);
        const Box2 roomBox = Box2::create(room.first, room.second,
                                          room.first + corner2.first,
                                          room.second + corner2.second);
        if (roomBox.intersects(mainBox)) continue;
        addMain(pieces, room.first, room.second, roomRot, rng, kind,
                /*large=*/false, /*integrity=*/0.8f);
    }
}

// Java OceanRuinGenerator.Piece.generate — OCEAN_FLOOR_WG snap, then
// method_14829 slope adjust, then template place with
// [BlockRot(integrity), IGNORE_AIR_AND_STRUCTURE_BLOCKS].
void placePiece(StructureContext& context, const PendingPiece& piece) {
    auto tpl = TemplateFeature::loadTemplate(piece.tpl);
    if (!tpl) return;

    const int posX = piece.x;
    const int posZ = piece.z;
    const int surfaceY = world::ChunkSerializer::surfaceYAfterCavesSolid(
        context.worldSeed, posX, posZ);

    // method_14829: transformAround((sizeX-1,0,sizeZ-1), NONE, rot, ORIGIN)
    // + pos gives the footprint's far corner; scan every column for the
    // first non-air/water/ice block at-or-below surfaceY-1 and drop the
    // whole piece to the deepest floor when the ruin straddles a slope.
    const auto farOff = rotateOffset(tpl->sizeX - 1, tpl->sizeZ - 1,
                                     piece.rotation);
    const int farX = posX + farOff.first;
    const int farZ = posZ + farOff.second;

    int y = surfaceY;
    {
        const int k = y - 1;
        int deepest = 512;
        int deepCount = 0;
        for (int x = std::min(posX, farX); x <= std::max(posX, farX); ++x) {
            for (int z = std::min(posZ, farZ); z <= std::max(posZ, farZ);
                 ++z) {
                // Java scans down from k skipping air/water/ice; the
                // cached seabed height is the same column query (ice is
                // not produced by overworld worldgen, so the tiny
                // difference is unreachable in practice).
                const int seabed = world::ChunkSerializer::surfaceYAfterCavesSolid(
                    context.worldSeed, x, z);
                const int o = std::min(k, seabed);
                deepest = std::min(deepest, o);
                if (o < k - 2) ++deepCount;
            }
        }
        const int p = std::abs(posX - farX);
        if (k - deepest > 2 && deepCount > p - 2) y = deepest + 1;
    }

    auto inVolume = [&](int wx, int wy, int wz) -> bool {
        return wx >= context.originX &&
               wx < context.originX + context.width &&
               wz >= context.originZ &&
               wz < context.originZ + context.depth &&
               wy >= context.minY && wy < context.minY + context.height;
    };
    const auto waterId = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:water", {}));
    const auto chestId = static_cast<std::uint16_t>(
        block::Blocks::stateId("minecraft:chest", {}));

    // Java Piece.handleMetadata — fires for structure-block DATA markers
    // inside this chunk's clip box regardless of integrity.
    auto onMetadata = [&](int wx, int wy, int wz, int /*rot*/,
                          const std::string& metadata) {
        if (!inVolume(wx, wy, wz)) return;
        if (metadata == "chest") {
            const std::size_t idx =
                (static_cast<std::size_t>(wy - context.minY) *
                     context.depth + (wz - context.originZ)) *
                    context.width + (wx - context.originX);
            context.blocks[idx] = chestId;
            world::ChestLoot::record(
                context.dimension, wx, wy, wz,
                piece.large ? "chests/underwater_ruin_big"
                            : "chests/underwater_ruin_small",
                context.worldSeed);
        } else if (metadata == "drowned") {
            world::PendingEntitySpawn spawn;
            spawn.dimension = context.dimension;
            spawn.type = "minecraft:drowned";
            spawn.x = wx + 0.5;
            spawn.y = wy;
            spawn.z = wz + 0.5;
            world::recordStructureEntitySpawn(spawn);
            const std::size_t idx =
                (static_cast<std::size_t>(wy - context.minY) *
                     context.depth + (wz - context.originZ)) *
                    context.width + (wx - context.originX);
            // Java: air above sea level, water at/below it.
            context.blocks[idx] = wy > kSeaLevel ? 0 : waterId;
        }
    };

    tpl->placeAnchored(context, posX, y, posZ, piece.rotation, 0,
                       /*carveAir=*/false, onMetadata,
                       /*mirror=*/0, piece.integrity);
}

} // namespace

// Port of net.minecraft.world.gen.feature.OceanRuinFeature +
// OceanRuinGenerator (1.16.1).
void UnderwaterRuinGenerator::generate(StructureContext& context) {
    TemplateFeature::forEachStart(
        context, kSpacing, kSeparation, kSeedModifier,
        /*scanChunks=*/4,
        [&](int wx, int wz) {
            RuinKind kind;
            return oceanBiomeKind(context.biomeAt(wx, wz).name, kind);
        },
        [&](int startWorldX, int startWorldZ) {
            // Java Start.init: BlockRotation.random consumes one
            // nextInt(4) BEFORE addPieces draws anything else.
            ::Random rng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ, 0x0CEA11);
            RuinKind kind;
            if (!oceanBiomeKind(
                    context.biomeAt(startWorldX + kChunk / 2,
                                    startWorldZ + kChunk / 2).name,
                    kind))
                return;

            const int rotation = rng.nextInt(4);
            const bool large = rng.nextFloat() <= kLargeProbability;
            const float integrity = large ? 0.9f : 0.8f;

            std::vector<PendingPiece> pieces;
            addMain(pieces, startWorldX, startWorldZ, rotation, rng, kind,
                    large, integrity);
            if (large && rng.nextFloat() <= kClusterProbability) {
                addCluster(pieces, rng, rotation, startWorldX, startWorldZ,
                           kind);
            }
            for (const auto& piece : pieces) placePiece(context, piece);
        });
}

} // namespace world::structure
