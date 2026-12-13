#include "world/structure/DesertTempleGenerator.h"

#include "block/Blocks.h"
#include "world/structure/PieceGen.h"
#include "util/Random.h"
#include "world/structure/StructureFeature.h"
#include "world/structure/TemplateFeature.h"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace world::structure {
namespace {

bool isDesertTempleBiome(const std::string& name) {
    return name == "desert" || name == "desert_hills" || name == "desert_lakes";
}

using Props = std::unordered_map<std::string, std::string>;

std::uint16_t sid(const std::string& name, const Props& props = {}) {
    return static_cast<std::uint16_t>(block::Blocks::stateId(name, props));
}

// Stairs with Java defaults (half=bottom, shape=straight).
std::uint16_t stairs(const std::string& name, const char* facing) {
    return sid(name, {{"facing", facing}, {"half", "bottom"},
                      {"shape", "straight"}});
}

} // namespace

// Port of net.minecraft.structure.DesertTempleGenerator (1.16.1).
// Single StructurePieceWithDimensions(21 x 15 x 21) at the start chunk
// origin, random horizontal facing, fixed Y=64 (Java never ground-snaps
// the desert temple — it can sit slightly buried or floating).
void DesertTempleGenerator::generate(StructureContext& context) {
    constexpr int CHUNK = 16;
    constexpr int SPACING = 32;
    constexpr int SEPARATION = 8;
    constexpr int SEED_MODIFIER = 14357617;
    const int firstChunkX = StructureFeature::floorDiv(context.originX, CHUNK) - 1;
    const int firstChunkZ = StructureFeature::floorDiv(context.originZ, CHUNK) - 1;
    const int lastChunkX = StructureFeature::floorDiv(context.originX + context.width - 1, CHUNK) + 1;
    const int lastChunkZ = StructureFeature::floorDiv(context.originZ + context.depth - 1, CHUNK) + 1;

    const std::uint16_t sandstone = sid("minecraft:sandstone");
    const std::uint16_t cutSandstone = sid("minecraft:cut_sandstone");
    const std::uint16_t chiseledSandstone = sid("minecraft:chiseled_sandstone");
    const std::uint16_t air = sid("minecraft:air");
    const std::uint16_t orangeTerracotta = sid("minecraft:orange_terracotta");
    const std::uint16_t blueTerracotta = sid("minecraft:blue_terracotta");
    const std::uint16_t tnt = sid("minecraft:tnt");
    const std::uint16_t slab = sid("minecraft:sandstone_slab", {{"type", "bottom"}});
    const std::uint16_t pressurePlate =
        sid("minecraft:stone_pressure_plate", {{"powered", "false"}});
    const char* kFacings[4] = {"north", "east", "south", "west"};

    for (int chunkX = firstChunkX; chunkX <= lastChunkX; ++chunkX) {
        for (int chunkZ = firstChunkZ; chunkZ <= lastChunkZ; ++chunkZ) {
            const auto [startChunkX, startChunkZ] = StructureFeature::getSpacedStartChunk(
                context.worldSeed, chunkX, chunkZ, SPACING, SEPARATION, SEED_MODIFIER);
            if (chunkX != startChunkX || chunkZ != startChunkZ) continue;

            const int startWorldX = chunkX * CHUNK;
            const int startWorldZ = chunkZ * CHUNK;
            if (!isDesertTempleBiome(
                    context.biomeAt(startWorldX + 9, startWorldZ + 9).name))
                continue;

            // Java: Direction.Type.HORIZONTAL.random — [N,E,S,W].
            ::Random rng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ, 0x5EED);
            const int facing = rng.nextInt(4);
            PieceGen piece(context, startWorldX, 64, startWorldZ,
                           21, 15, 21, facing);

            // ---- base floor + descending pyramid layers ----
            piece.fillOutline(0, -4, 0, 20, 0, 20, sandstone, sandstone, false);
            for (int i = 1; i <= 9; ++i) {
                piece.fillOutline(i, i, i, 20 - i, i, 20 - i,
                                  sandstone, sandstone, false);
                piece.fillOutline(i + 1, i, i + 1, 19 - i, i, 19 - i,
                                  air, air, false);
            }
            for (int i = 0; i < 21; ++i)
                for (int j = 0; j < 21; ++j)
                    piece.fillDown(sandstone, i, -5, j);

            // ---- corner towers ----
            const std::uint16_t stairN = stairs("minecraft:sandstone_stairs", "north");
            const std::uint16_t stairS = stairs("minecraft:sandstone_stairs", "south");
            const std::uint16_t stairE = stairs("minecraft:sandstone_stairs", "east");
            const std::uint16_t stairW = stairs("minecraft:sandstone_stairs", "west");

            piece.fillOutline(0, 0, 0, 4, 9, 4, sandstone, air, false);
            piece.fillOutline(1, 10, 1, 3, 10, 3, sandstone, sandstone, false);
            piece.addBlock(2, 10, 0, stairN);
            piece.addBlock(2, 10, 4, stairS);
            piece.addBlock(0, 10, 2, stairE);
            piece.addBlock(4, 10, 2, stairW);

            piece.fillOutline(16, 0, 0, 20, 9, 4, sandstone, air, false);
            piece.fillOutline(17, 10, 1, 19, 10, 3, sandstone, sandstone, false);
            piece.addBlock(18, 10, 0, stairN);
            piece.addBlock(18, 10, 4, stairS);
            piece.addBlock(16, 10, 2, stairE);
            piece.addBlock(20, 10, 2, stairW);

            // ---- north entrance ----
            piece.fillOutline(8, 0, 0, 12, 4, 4, sandstone, air, false);
            piece.fillOutline(9, 1, 0, 11, 3, 4, air, air, false);
            piece.addBlock(9, 1, 1, cutSandstone);
            piece.addBlock(9, 2, 1, cutSandstone);
            piece.addBlock(9, 3, 1, cutSandstone);
            piece.addBlock(10, 3, 1, cutSandstone);
            piece.addBlock(11, 3, 1, cutSandstone);
            piece.addBlock(11, 2, 1, cutSandstone);
            piece.addBlock(11, 1, 1, cutSandstone);

            piece.fillOutline(4, 1, 1, 8, 3, 3, sandstone, air, false);
            piece.fillOutline(4, 1, 2, 8, 2, 2, air, air, false);
            piece.fillOutline(12, 1, 1, 16, 3, 3, sandstone, air, false);
            piece.fillOutline(12, 1, 2, 16, 2, 2, air, air, false);

            // ---- roof + central opening ----
            piece.fillOutline(5, 4, 5, 15, 4, 15, sandstone, sandstone, false);
            piece.fillOutline(9, 4, 9, 11, 4, 11, air, air, false);
            piece.fillOutline(8, 1, 8, 8, 3, 8, cutSandstone, cutSandstone, false);
            piece.fillOutline(12, 1, 8, 12, 3, 8, cutSandstone, cutSandstone, false);
            piece.fillOutline(8, 1, 12, 8, 3, 12, cutSandstone, cutSandstone, false);
            piece.fillOutline(12, 1, 12, 12, 3, 12, cutSandstone, cutSandstone, false);

            piece.fillOutline(1, 1, 5, 4, 4, 11, sandstone, sandstone, false);
            piece.fillOutline(16, 1, 5, 19, 4, 11, sandstone, sandstone, false);
            piece.fillOutline(6, 7, 9, 6, 7, 11, sandstone, sandstone, false);
            piece.fillOutline(14, 7, 9, 14, 7, 11, sandstone, sandstone, false);
            piece.fillOutline(5, 5, 9, 5, 7, 11, cutSandstone, cutSandstone, false);
            piece.fillOutline(15, 5, 9, 15, 7, 11, cutSandstone, cutSandstone, false);
            piece.addBlock(5, 5, 10, air);
            piece.addBlock(5, 6, 10, air);
            piece.addBlock(6, 6, 10, air);
            piece.addBlock(15, 5, 10, air);
            piece.addBlock(15, 6, 10, air);
            piece.addBlock(14, 6, 10, air);

            // ---- treasure room entrances ----
            piece.fillOutline(2, 4, 4, 2, 6, 4, air, air, false);
            piece.fillOutline(18, 4, 4, 18, 6, 4, air, air, false);
            piece.addBlock(2, 4, 5, stairN);
            piece.addBlock(2, 3, 4, stairN);
            piece.addBlock(18, 4, 5, stairN);
            piece.addBlock(18, 3, 4, stairN);
            piece.fillOutline(1, 1, 3, 2, 2, 3, sandstone, sandstone, false);
            piece.fillOutline(18, 1, 3, 19, 2, 3, sandstone, sandstone, false);
            piece.addBlock(1, 1, 2, sandstone);
            piece.addBlock(19, 1, 2, sandstone);
            piece.addBlock(1, 2, 2, slab);
            piece.addBlock(19, 2, 2, slab);
            piece.addBlock(2, 1, 2, stairW);
            piece.addBlock(18, 1, 2, stairE);

            // ---- side corridors ----
            piece.fillOutline(4, 3, 5, 4, 3, 17, sandstone, sandstone, false);
            piece.fillOutline(16, 3, 5, 16, 3, 17, sandstone, sandstone, false);
            piece.fillOutline(3, 1, 5, 4, 2, 16, air, air, false);
            piece.fillOutline(16, 1, 5, 17, 2, 16, air, air, false);
            for (int l = 5; l <= 17; l += 2) {
                piece.addBlock(4, 1, l, cutSandstone);
                piece.addBlock(4, 2, l, chiseledSandstone);
                piece.addBlock(16, 1, l, cutSandstone);
                piece.addBlock(16, 2, l, chiseledSandstone);
            }

            // ---- terracotta floor pattern ----
            piece.addBlock(10, 0, 7, orangeTerracotta);
            piece.addBlock(10, 0, 8, orangeTerracotta);
            piece.addBlock(9, 0, 9, orangeTerracotta);
            piece.addBlock(11, 0, 9, orangeTerracotta);
            piece.addBlock(8, 0, 10, orangeTerracotta);
            piece.addBlock(12, 0, 10, orangeTerracotta);
            piece.addBlock(7, 0, 10, orangeTerracotta);
            piece.addBlock(13, 0, 10, orangeTerracotta);
            piece.addBlock(9, 0, 11, orangeTerracotta);
            piece.addBlock(11, 0, 11, orangeTerracotta);
            piece.addBlock(10, 0, 12, orangeTerracotta);
            piece.addBlock(10, 0, 13, orangeTerracotta);
            piece.addBlock(10, 0, 10, blueTerracotta);

            // ---- front/back decorative walls (local l = 0 or 20) ----
            for (int l = 0; l <= 20; l += 20) {
                piece.addBlock(l, 2, 1, cutSandstone);
                piece.addBlock(l, 2, 2, orangeTerracotta);
                piece.addBlock(l, 2, 3, cutSandstone);
                piece.addBlock(l, 3, 1, cutSandstone);
                piece.addBlock(l, 3, 2, orangeTerracotta);
                piece.addBlock(l, 3, 3, cutSandstone);
                piece.addBlock(l, 4, 1, orangeTerracotta);
                piece.addBlock(l, 4, 2, chiseledSandstone);
                piece.addBlock(l, 4, 3, orangeTerracotta);
                piece.addBlock(l, 5, 1, cutSandstone);
                piece.addBlock(l, 5, 2, orangeTerracotta);
                piece.addBlock(l, 5, 3, cutSandstone);
                piece.addBlock(l, 6, 1, orangeTerracotta);
                piece.addBlock(l, 6, 2, chiseledSandstone);
                piece.addBlock(l, 6, 3, orangeTerracotta);
                piece.addBlock(l, 7, 1, orangeTerracotta);
                piece.addBlock(l, 7, 2, orangeTerracotta);
                piece.addBlock(l, 7, 3, orangeTerracotta);
                piece.addBlock(l, 8, 1, cutSandstone);
                piece.addBlock(l, 8, 2, cutSandstone);
                piece.addBlock(l, 8, 3, cutSandstone);
            }
            for (int l = 2; l <= 18; l += 16) {
                // Java: l = 2; l <= width-3; l += width-3-2  ->  2, 18
                piece.addBlock(l - 1, 2, 0, cutSandstone);
                piece.addBlock(l, 2, 0, orangeTerracotta);
                piece.addBlock(l + 1, 2, 0, cutSandstone);
                piece.addBlock(l - 1, 3, 0, cutSandstone);
                piece.addBlock(l, 3, 0, orangeTerracotta);
                piece.addBlock(l + 1, 3, 0, cutSandstone);
                piece.addBlock(l - 1, 4, 0, orangeTerracotta);
                piece.addBlock(l, 4, 0, chiseledSandstone);
                piece.addBlock(l + 1, 4, 0, orangeTerracotta);
                piece.addBlock(l - 1, 5, 0, cutSandstone);
                piece.addBlock(l, 5, 0, orangeTerracotta);
                piece.addBlock(l + 1, 5, 0, cutSandstone);
                piece.addBlock(l - 1, 6, 0, orangeTerracotta);
                piece.addBlock(l, 6, 0, chiseledSandstone);
                piece.addBlock(l + 1, 6, 0, orangeTerracotta);
                piece.addBlock(l - 1, 7, 0, orangeTerracotta);
                piece.addBlock(l, 7, 0, orangeTerracotta);
                piece.addBlock(l + 1, 7, 0, orangeTerracotta);
                piece.addBlock(l - 1, 8, 0, cutSandstone);
                piece.addBlock(l, 8, 0, cutSandstone);
                piece.addBlock(l + 1, 8, 0, cutSandstone);
            }
            piece.fillOutline(8, 4, 0, 12, 6, 0, cutSandstone, cutSandstone, false);
            piece.addBlock(8, 6, 0, air);
            piece.addBlock(12, 6, 0, air);
            piece.addBlock(9, 5, 0, orangeTerracotta);
            piece.addBlock(10, 5, 0, chiseledSandstone);
            piece.addBlock(11, 5, 0, orangeTerracotta);

            // ---- underground treasure room ----
            piece.fillOutline(8, -14, 8, 12, -11, 12, cutSandstone, cutSandstone, false);
            piece.fillOutline(8, -10, 8, 12, -10, 12, chiseledSandstone, chiseledSandstone, false);
            piece.fillOutline(8, -9, 8, 12, -9, 12, cutSandstone, cutSandstone, false);
            piece.fillOutline(8, -8, 8, 12, -1, 12, sandstone, sandstone, false);
            piece.fillOutline(9, -11, 9, 11, -1, 11, air, air, false);

            // TNT + pressure plate trap
            piece.addBlock(10, -11, 10, pressurePlate);
            piece.fillOutline(9, -13, 9, 11, -13, 11, tnt, air, false);
            piece.addBlock(8, -11, 10, air);
            piece.addBlock(8, -10, 10, air);
            piece.addBlock(7, -10, 10, chiseledSandstone);
            piece.addBlock(7, -11, 10, cutSandstone);
            piece.addBlock(12, -11, 10, air);
            piece.addBlock(12, -10, 10, air);
            piece.addBlock(13, -10, 10, chiseledSandstone);
            piece.addBlock(13, -11, 10, cutSandstone);
            piece.addBlock(10, -11, 8, air);
            piece.addBlock(10, -10, 8, air);
            piece.addBlock(10, -10, 7, chiseledSandstone);
            piece.addBlock(10, -11, 7, cutSandstone);
            piece.addBlock(10, -11, 12, air);
            piece.addBlock(10, -10, 12, air);
            piece.addBlock(10, -10, 13, chiseledSandstone);
            piece.addBlock(10, -11, 13, cutSandstone);

            // ---- one loot chest per horizontal direction ----
            // Java iterates Direction.Type.HORIZONTAL = [N,E,S,W];
            // chest local pos = (10 + offsetX*2, -11, 10 + offsetZ*2).
            static const int kCX[4] = {10, 12, 10, 8};
            static const int kCZ[4] = {8, 10, 12, 10};
            for (int d = 0; d < 4; ++d)
                piece.addChest(kCX[d], -11, kCZ[d], "chests/desert_pyramid");
        }
    }
}

} // namespace world::structure
