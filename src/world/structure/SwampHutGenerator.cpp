#include "world/structure/SwampHutGenerator.h"

#include "block/Blocks.h"
#include "world/structure/PieceGen.h"
#include "util/Random.h"
#include "world/structure/StructureFeature.h"
#include "world/structure/TemplateFeature.h"
#include "world/StructureEntitySpawns.h"

#include <cstdint>
#include <string>
#include <unordered_map>

namespace world::structure {
namespace {

bool isSwamp(const std::string& name) {
    return name == "swamp" || name == "swamp_hills";
}

using Props = std::unordered_map<std::string, std::string>;

std::uint16_t sid(const std::string& name, const Props& props = {}) {
    return static_cast<std::uint16_t>(block::Blocks::stateId(name, props));
}

std::uint16_t spruceStairs(const char* facing, const char* shape) {
    return sid("minecraft:spruce_stairs",
               {{"facing", facing}, {"half", "bottom"}, {"shape", shape}});
}

std::uint16_t oakFence() {
    return sid("minecraft:oak_fence",
               {{"east", "false"}, {"north", "false"}, {"south", "false"},
                {"up", "false"}, {"west", "false"}});
}

// Java Direction.Type.HORIZONTAL order for the witch/cat marker.
// applyXTransform(2, 5) / applyZTransform(2, 5) local coords.
void spawnMarker(StructureContext& context, const PieceGen& piece,
                 const char* type) {
    world::PendingEntitySpawn spawn;
    spawn.dimension = context.dimension;
    spawn.type = type;
    spawn.x = piece.applyX(2, 5) + 0.5;
    spawn.y = piece.applyY(2);
    spawn.z = piece.applyZ(2, 5) + 0.5;
    world::recordStructureEntitySpawn(spawn);
}

} // namespace

// Port of net.minecraft.structure.SwampHutGenerator (1.16.1).
// Single piece 7x7x9, random facing, ground-snapped via method_14839.
void SwampHutGenerator::generate(StructureContext& context) {
    constexpr int CHUNK = 16;
    constexpr int SPACING = 32;
    constexpr int SEPARATION = 8;
    constexpr int SEED_MODIFIER = 14357620;
    const int firstChunkX = StructureFeature::floorDiv(context.originX, CHUNK) - 1;
    const int firstChunkZ = StructureFeature::floorDiv(context.originZ, CHUNK) - 1;
    const int lastChunkX = StructureFeature::floorDiv(context.originX + context.width - 1, CHUNK) + 1;
    const int lastChunkZ = StructureFeature::floorDiv(context.originZ + context.depth - 1, CHUNK) + 1;

    const std::uint16_t planks = sid("minecraft:spruce_planks");
    const std::uint16_t log = sid("minecraft:oak_log", {{"axis", "y"}});
    const std::uint16_t fence = oakFence();
    const std::uint16_t air = sid("minecraft:air");
    const std::uint16_t mushroom = sid("minecraft:potted_red_mushroom");
    const std::uint16_t crafting = sid("minecraft:crafting_table");
    const std::uint16_t cauldron = sid("minecraft:cauldron", {{"level", "0"}});

    for (int chunkX = firstChunkX; chunkX <= lastChunkX; ++chunkX) {
        for (int chunkZ = firstChunkZ; chunkZ <= lastChunkZ; ++chunkZ) {
            const auto [startChunkX, startChunkZ] = StructureFeature::getSpacedStartChunk(
                context.worldSeed, chunkX, chunkZ, SPACING, SEPARATION, SEED_MODIFIER);
            if (chunkX != startChunkX || chunkZ != startChunkZ) continue;

            const int startWorldX = chunkX * CHUNK;
            const int startWorldZ = chunkZ * CHUNK;
            if (!isSwamp(context.biomeAt(startWorldX + 9, startWorldZ + 9).name))
                continue;

            ::Random rng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ, 0x5EED);
            const int facing = rng.nextInt(4);
            PieceGen piece(context, startWorldX, 64, startWorldZ, 7, 7, 9, facing);
            if (!piece.groundSnap(0)) continue;

            piece.fillOutline(1, 1, 1, 5, 1, 7, planks, planks, false);
            piece.fillOutline(1, 4, 2, 5, 4, 7, planks, planks, false);
            piece.fillOutline(2, 1, 0, 4, 1, 0, planks, planks, false);
            piece.fillOutline(2, 2, 2, 3, 3, 2, planks, planks, false);
            piece.fillOutline(1, 2, 3, 1, 3, 6, planks, planks, false);
            piece.fillOutline(5, 2, 3, 5, 3, 6, planks, planks, false);
            piece.fillOutline(2, 2, 7, 4, 3, 7, planks, planks, false);
            piece.fillOutline(1, 0, 2, 1, 3, 2, log, log, false);
            piece.fillOutline(5, 0, 2, 5, 3, 2, log, log, false);
            piece.fillOutline(1, 0, 7, 1, 3, 7, log, log, false);
            piece.fillOutline(5, 0, 7, 5, 3, 7, log, log, false);
            piece.addBlock(2, 3, 2, fence);
            piece.addBlock(3, 3, 7, fence);
            piece.addBlock(1, 3, 4, air);
            piece.addBlock(5, 3, 4, air);
            piece.addBlock(5, 3, 5, air);
            piece.addBlock(1, 3, 5, mushroom);
            piece.addBlock(3, 2, 6, crafting);
            piece.addBlock(4, 2, 6, cauldron);
            piece.addBlock(1, 2, 1, fence);
            piece.addBlock(5, 2, 1, fence);

            // Roof: spruce stairs, facing N/E/W/S per side, outer corners.
            piece.fillOutline(0, 4, 1, 6, 4, 1, spruceStairs("north", "straight"),
                              spruceStairs("north", "straight"), false);
            piece.fillOutline(0, 4, 2, 0, 4, 7, spruceStairs("east", "straight"),
                              spruceStairs("east", "straight"), false);
            piece.fillOutline(6, 4, 2, 6, 4, 7, spruceStairs("west", "straight"),
                              spruceStairs("west", "straight"), false);
            piece.fillOutline(0, 4, 8, 6, 4, 8, spruceStairs("south", "straight"),
                              spruceStairs("south", "straight"), false);
            piece.addBlock(0, 4, 1, spruceStairs("north", "outer_right"));
            piece.addBlock(6, 4, 1, spruceStairs("north", "outer_left"));
            piece.addBlock(0, 4, 8, spruceStairs("south", "outer_left"));
            piece.addBlock(6, 4, 8, spruceStairs("south", "outer_right"));

            // Support logs reaching into the ground.
            for (int i = 2; i <= 7; i += 5)
                for (int j = 1; j <= 5; j += 4)
                    piece.fillDown(log, j, -1, i);

            // Witch + cat markers (Java spawns both inside the hut; the
            // spawn channel dedupes across chunk passes). Cat has no entity
            // type registered yet — the record is a harmless no-op until it
            // is.
            spawnMarker(context, piece, "minecraft:witch");
            spawnMarker(context, piece, "minecraft:cat");
        }
    }
}

} // namespace world::structure
