#include "world/structure/JungleTempleGenerator.h"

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

bool isJungle(const std::string& name) {
    return name == "jungle" || name == "jungle_hills" || name == "jungle_edge" ||
           name == "modified_jungle" || name == "modified_jungle_edge" ||
           name == "bamboo_jungle" || name == "bamboo_jungle_hills";
}

using Props = std::unordered_map<std::string, std::string>;

std::uint16_t sid(const std::string& name, const Props& props = {}) {
    return static_cast<std::uint16_t>(block::Blocks::stateId(name, props));
}

std::uint16_t stairs(const char* facing) {
    return sid("minecraft:cobblestone_stairs",
               {{"facing", facing}, {"half", "bottom"}, {"shape", "straight"}});
}

} // namespace

// Port of net.minecraft.structure.JungleTempleGenerator (1.16.1).
// Single piece 12x10x15, random facing, ground-snapped via method_14839.
// CobblestoneRandomizer: 40% cobblestone / 60% mossy_cobblestone per cell.
void JungleTempleGenerator::generate(StructureContext& context) {
    constexpr int CHUNK = 16;
    constexpr int SPACING = 32;
    constexpr int SEPARATION = 8;
    constexpr int SEED_MODIFIER = 14357619;
    const int firstChunkX = StructureFeature::floorDiv(context.originX, CHUNK) - 1;
    const int firstChunkZ = StructureFeature::floorDiv(context.originZ, CHUNK) - 1;
    const int lastChunkX = StructureFeature::floorDiv(context.originX + context.width - 1, CHUNK) + 1;
    const int lastChunkZ = StructureFeature::floorDiv(context.originZ + context.depth - 1, CHUNK) + 1;

    const std::uint16_t air = sid("minecraft:air");
    const std::uint16_t mossy = sid("minecraft:mossy_cobblestone");
    const std::uint16_t chiseled = sid("minecraft:chiseled_stone_bricks");
    const std::uint16_t stairE = stairs("east");
    const std::uint16_t stairW = stairs("west");
    const std::uint16_t stairS = stairs("south");
    const std::uint16_t stairN = stairs("north");

    // Stateful blocks (full prop sets so canonical keys match variants).
    const std::uint16_t hookE = sid("minecraft:tripwire_hook",
        {{"attached", "true"}, {"facing", "east"}, {"powered", "false"}});
    const std::uint16_t hookW = sid("minecraft:tripwire_hook",
        {{"attached", "true"}, {"facing", "west"}, {"powered", "false"}});
    const std::uint16_t hookN = sid("minecraft:tripwire_hook",
        {{"attached", "true"}, {"facing", "north"}, {"powered", "false"}});
    const std::uint16_t hookS = sid("minecraft:tripwire_hook",
        {{"attached", "true"}, {"facing", "south"}, {"powered", "false"}});
    auto tripwire = [&](bool n, bool e, bool s, bool w) {
        return sid("minecraft:tripwire",
            {{"attached", "true"}, {"north", n ? "true" : "false"},
             {"east", e ? "true" : "false"}, {"south", s ? "true" : "false"},
             {"west", w ? "true" : "false"}});
    };
    auto wire = [&](const char* n, const char* e, const char* s, const char* w) {
        return sid("minecraft:redstone_wire",
            {{"north", n}, {"east", e}, {"south", s}, {"west", w},
             {"power", "0"}});
    };
    const std::string side = "side";
    const std::uint16_t wireNS = wire(side.c_str(), "none", side.c_str(), "none");
    auto vine = [&](bool n, bool e, bool s, bool w, bool u) {
        return sid("minecraft:vine",
            {{"north", n ? "true" : "false"}, {"east", e ? "true" : "false"},
             {"south", s ? "true" : "false"}, {"west", w ? "true" : "false"},
             {"up", u ? "true" : "false"}});
    };
    auto lever = [&](const char* facing) {
        return sid("minecraft:lever",
            {{"face", "wall"}, {"facing", facing}, {"powered", "false"}});
    };
    auto piston = [&](const char* facing) {
        return sid("minecraft:sticky_piston",
            {{"extended", "false"}, {"facing", facing}});
    };
    auto repeater = [&](const char* facing) {
        return sid("minecraft:repeater",
            {{"delay", "1"}, {"facing", facing}, {"locked", "false"},
             {"powered", "false"}});
    };
    auto dispenser = [&](const char* facing) {
        return sid("minecraft:dispenser", {{"facing", facing}});
    };

    for (int chunkX = firstChunkX; chunkX <= lastChunkX; ++chunkX) {
        for (int chunkZ = firstChunkZ; chunkZ <= lastChunkZ; ++chunkZ) {
            const auto [startChunkX, startChunkZ] = StructureFeature::getSpacedStartChunk(
                context.worldSeed, chunkX, chunkZ, SPACING, SEPARATION, SEED_MODIFIER);
            if (chunkX != startChunkX || chunkZ != startChunkZ) continue;

            const int startWorldX = chunkX * CHUNK;
            const int startWorldZ = chunkZ * CHUNK;
            if (!isJungle(context.biomeAt(startWorldX + 9, startWorldZ + 9).name))
                continue;

            ::Random faceRng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ, 0x5EED);
            const int facing = faceRng.nextInt(4);
            PieceGen piece(context, startWorldX, 64, startWorldZ,
                           12, 10, 15, facing);
            if (!piece.groundSnap(0)) continue;

            // Per-chunk deterministic random for CobblestoneRandomizer —
            // Java uses the chunk's own Random; each chunk pass only writes
            // its own cells so per-chunk seeding is equivalent.
            ::Random rng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ,
                0xC0BB1E ^ (chunkX * 31 + chunkZ));
            const std::uint16_t cobble = sid("minecraft:cobblestone");
            auto cobbleFor = [&](int, int, int, bool) -> std::uint16_t {
                return rng.nextFloat() < 0.4f ? cobble : mossy;
            };

            // ---- foundation + ground floor ----
            piece.fillOutlineRandom(0, -4, 0, 11, 0, 14, false, rng, cobbleFor);
            piece.fillOutlineRandom(2, 1, 2, 9, 2, 2, false, rng, cobbleFor);
            piece.fillOutlineRandom(2, 1, 12, 9, 2, 12, false, rng, cobbleFor);
            piece.fillOutlineRandom(2, 1, 3, 2, 2, 11, false, rng, cobbleFor);
            piece.fillOutlineRandom(9, 1, 3, 9, 2, 11, false, rng, cobbleFor);

            // ---- walls ----
            piece.fillOutlineRandom(1, 3, 1, 10, 6, 1, false, rng, cobbleFor);
            piece.fillOutlineRandom(1, 3, 13, 10, 6, 13, false, rng, cobbleFor);
            piece.fillOutlineRandom(1, 3, 2, 1, 6, 12, false, rng, cobbleFor);
            piece.fillOutlineRandom(10, 3, 2, 10, 6, 12, false, rng, cobbleFor);
            piece.fillOutlineRandom(2, 3, 2, 9, 3, 12, false, rng, cobbleFor);
            piece.fillOutlineRandom(2, 6, 2, 9, 6, 12, false, rng, cobbleFor);
            piece.fillOutlineRandom(3, 7, 3, 8, 7, 11, false, rng, cobbleFor);
            piece.fillOutlineRandom(4, 8, 4, 7, 8, 10, false, rng, cobbleFor);

            // ---- interior carves ----
            piece.fill(3, 1, 3, 8, 2, 11);
            piece.fill(4, 3, 6, 7, 3, 9);
            piece.fill(2, 4, 2, 9, 5, 12);
            piece.fill(4, 6, 5, 7, 6, 9);
            piece.fill(5, 7, 6, 6, 7, 8);
            piece.fill(5, 1, 2, 6, 2, 2);
            piece.fill(5, 2, 12, 6, 2, 12);
            piece.fill(5, 5, 1, 6, 5, 1);
            piece.fill(5, 5, 13, 6, 5, 13);
            piece.addBlock(1, 5, 5, air);
            piece.addBlock(10, 5, 5, air);
            piece.addBlock(1, 5, 9, air);
            piece.addBlock(10, 5, 9, air);

            // ---- window frames (i = 0, 14 on z edges; i = 0, 11 on x edges)
            for (int i = 0; i <= 14; i += 14) {
                piece.fillOutlineRandom(2, 4, i, 2, 5, i, false, rng, cobbleFor);
                piece.fillOutlineRandom(4, 4, i, 4, 5, i, false, rng, cobbleFor);
                piece.fillOutlineRandom(7, 4, i, 7, 5, i, false, rng, cobbleFor);
                piece.fillOutlineRandom(9, 4, i, 9, 5, i, false, rng, cobbleFor);
            }
            piece.fillOutlineRandom(5, 6, 0, 6, 6, 0, false, rng, cobbleFor);
            for (int i = 0; i <= 11; i += 11) {
                for (int j = 2; j <= 12; j += 2)
                    piece.fillOutlineRandom(i, 4, j, i, 5, j, false, rng, cobbleFor);
                piece.fillOutlineRandom(i, 6, 5, i, 6, 5, false, rng, cobbleFor);
                piece.fillOutlineRandom(i, 6, 9, i, 6, 9, false, rng, cobbleFor);
            }
            piece.fillOutlineRandom(2, 7, 2, 2, 9, 2, false, rng, cobbleFor);
            piece.fillOutlineRandom(9, 7, 2, 9, 9, 2, false, rng, cobbleFor);
            piece.fillOutlineRandom(2, 7, 12, 2, 9, 12, false, rng, cobbleFor);
            piece.fillOutlineRandom(9, 7, 12, 9, 9, 12, false, rng, cobbleFor);
            piece.fillOutlineRandom(4, 9, 4, 4, 9, 4, false, rng, cobbleFor);
            piece.fillOutlineRandom(7, 9, 4, 7, 9, 4, false, rng, cobbleFor);
            piece.fillOutlineRandom(4, 9, 10, 4, 9, 10, false, rng, cobbleFor);
            piece.fillOutlineRandom(7, 9, 10, 7, 9, 10, false, rng, cobbleFor);
            piece.fillOutlineRandom(5, 9, 7, 6, 9, 7, false, rng, cobbleFor);

            // ---- roof stairs + entrance ----
            piece.addBlock(5, 9, 6, stairN);
            piece.addBlock(6, 9, 6, stairN);
            piece.addBlock(5, 9, 8, stairS);
            piece.addBlock(6, 9, 8, stairS);
            piece.addBlock(4, 0, 0, stairN);
            piece.addBlock(5, 0, 0, stairN);
            piece.addBlock(6, 0, 0, stairN);
            piece.addBlock(7, 0, 0, stairN);
            piece.addBlock(4, 1, 8, stairN);
            piece.addBlock(4, 2, 9, stairN);
            piece.addBlock(4, 3, 10, stairN);
            piece.addBlock(7, 1, 8, stairN);
            piece.addBlock(7, 2, 9, stairN);
            piece.addBlock(7, 3, 10, stairN);
            piece.fillOutlineRandom(4, 1, 9, 4, 1, 9, false, rng, cobbleFor);
            piece.fillOutlineRandom(7, 1, 9, 7, 1, 9, false, rng, cobbleFor);
            piece.fillOutlineRandom(4, 1, 10, 7, 2, 10, false, rng, cobbleFor);
            piece.fillOutlineRandom(5, 4, 5, 6, 4, 5, false, rng, cobbleFor);
            piece.addBlock(4, 4, 5, stairE);
            piece.addBlock(7, 4, 5, stairW);

            // ---- lever pit (k loop 0..3) ----
            for (int k = 0; k < 4; ++k) {
                piece.addBlock(5, -k, 6 + k, stairS);
                piece.addBlock(6, -k, 6 + k, stairS);
                piece.fill(5, -k, 7 + k, 6, -k, 9 + k);
            }

            // ---- lower level + trench ----
            piece.fill(1, -3, 12, 10, -1, 13);
            piece.fill(1, -3, 1, 3, -1, 13);
            piece.fill(1, -3, 1, 9, -1, 5);
            for (int k = 1; k <= 13; k += 2)
                piece.fillOutlineRandom(1, -3, k, 1, -2, k, false, rng, cobbleFor);
            for (int k = 2; k <= 12; k += 2)
                piece.fillOutlineRandom(1, -1, k, 3, -1, k, false, rng, cobbleFor);
            piece.fillOutlineRandom(2, -2, 1, 5, -2, 1, false, rng, cobbleFor);
            piece.fillOutlineRandom(7, -2, 1, 9, -2, 1, false, rng, cobbleFor);
            piece.fillOutlineRandom(6, -3, 1, 6, -3, 1, false, rng, cobbleFor);
            piece.fillOutlineRandom(6, -1, 1, 6, -1, 1, false, rng, cobbleFor);

            // ---- tripwire #1 (z=8 corridor) ----
            piece.addBlock(1, -3, 8, hookE);
            piece.addBlock(4, -3, 8, hookW);
            piece.addBlock(2, -3, 8, tripwire(false, true, false, true));
            piece.addBlock(3, -3, 8, tripwire(false, true, false, true));
            // redstone: north=side south=side at x=5, z=7..2
            piece.addBlock(5, -3, 7, wireNS);
            piece.addBlock(5, -3, 6, wireNS);
            piece.addBlock(5, -3, 5, wireNS);
            piece.addBlock(5, -3, 4, wireNS);
            piece.addBlock(5, -3, 3, wireNS);
            piece.addBlock(5, -3, 2, wireNS);
            // corner pieces
            piece.addBlock(5, -3, 1,
                wire("side", "none", "none", "side")); // N side + W side
            piece.addBlock(4, -3, 1,
                wire("none", "side", "none", "side")); // E side + W side
            piece.addBlock(3, -3, 1, mossy);
            piece.addDispenser(3, -2, 1, 2 /*NORTH*/,
                               "chests/jungle_temple_dispenser");
            piece.addBlock(3, -2, 2, vine(false, false, true, false, false));

            // ---- tripwire #2 (x=7 corridor) ----
            piece.addBlock(7, -3, 1, hookN);
            piece.addBlock(7, -3, 5, hookS);
            for (int z = 2; z <= 4; ++z)
                piece.addBlock(7, -3, z, tripwire(true, false, true, false));
            piece.addBlock(8, -3, 6,
                wire("none", "side", "none", "side")); // E side + W side
            piece.addBlock(9, -3, 6,
                wire("none", "none", "side", "side")); // W side + S side
            piece.addBlock(9, -3, 5,
                wire("side", "up", "side", "none"));   // N+S side, E up
            piece.addBlock(9, -3, 4, mossy);
            piece.addBlock(9, -2, 4, wireNS);
            piece.addDispenser(9, -2, 3, 4 /*WEST*/,
                               "chests/jungle_temple_dispenser");
            piece.addBlock(8, -1, 3, vine(false, true, false, false, false));
            piece.addBlock(8, -2, 3, vine(false, true, false, false, false));
            piece.addChest(8, -3, 3, "chests/jungle_temple");

            // ---- mossy accents + redstone to pistons ----
            piece.addBlock(9, -3, 2, mossy);
            piece.addBlock(8, -3, 1, mossy);
            piece.addBlock(4, -3, 5, mossy);
            piece.addBlock(5, -2, 5, mossy);
            piece.addBlock(5, -1, 5, mossy);
            piece.addBlock(6, -3, 5, mossy);
            piece.addBlock(7, -2, 5, mossy);
            piece.addBlock(7, -1, 5, mossy);
            piece.addBlock(8, -3, 5, mossy);
            piece.fillOutlineRandom(9, -1, 1, 9, -1, 5, false, rng, cobbleFor);
            piece.fill(8, -3, 8, 10, -1, 10);
            piece.addBlock(8, -2, 11, chiseled);
            piece.addBlock(9, -2, 11, chiseled);
            piece.addBlock(10, -2, 11, chiseled);
            const std::uint16_t leverN = lever("north");
            piece.addBlock(8, -2, 12, leverN);
            piece.addBlock(9, -2, 12, leverN);
            piece.addBlock(10, -2, 12, leverN);
            piece.fillOutlineRandom(8, -3, 8, 8, -3, 10, false, rng, cobbleFor);
            piece.fillOutlineRandom(10, -3, 8, 10, -3, 10, false, rng, cobbleFor);
            piece.addBlock(10, -2, 9, mossy);
            piece.addBlock(8, -2, 9, wireNS);
            piece.addBlock(8, -2, 10, wireNS);
            piece.addBlock(10, -1, 9,
                wire("side", "side", "side", "side"));
            piece.addBlock(9, -2, 8, piston("up"));
            piece.addBlock(10, -2, 8, piston("west"));
            piece.addBlock(10, -1, 8, piston("west"));
            piece.addBlock(10, -2, 10, repeater("north"));
            piece.addChest(9, -3, 10, "chests/jungle_temple");
        }
    }
}

} // namespace world::structure
