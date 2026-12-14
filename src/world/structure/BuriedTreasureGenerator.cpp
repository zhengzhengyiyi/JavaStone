#include "world/structure/BuriedTreasureGenerator.h"

#include "block/Blocks.h"
#include "world/ChestLoot.h"
#include "world/Heightmap.h"
#include "world/gen/ChunkRandom.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace world::structure {
namespace {

int floorDiv(int value, int divisor) {
    int quotient = value / divisor;
    if (value % divisor < 0) --quotient;
    return quotient;
}

bool isTreasureBiome(const std::string& name) {
    // Java: BURIED_TREASURE is only on BeachBiome and SnowyBeachBiome.
    return name == "beach" || name == "snowy_beach";
}

void setBlock(StructureContext& context, int x, int y, int z, std::uint16_t id) {
    if (x < 0 || x >= context.width || z < 0 || z >= context.depth ||
        y < context.minY || y >= context.minY + context.height) return;
    context.blocks[(static_cast<std::size_t>(y - context.minY) * context.depth + z) * context.width + x] = id;
}

} // namespace

void BuriedTreasureGenerator::generate(StructureContext& context) {
    constexpr int CHUNK_SIZE = 16;
    constexpr int SEED_MODIFIER = 10387320;
    const int firstChunkX = floorDiv(context.originX, CHUNK_SIZE);
    const int firstChunkZ = floorDiv(context.originZ, CHUNK_SIZE);
    const int lastChunkX = floorDiv(context.originX + context.width - 1, CHUNK_SIZE);
    const int lastChunkZ = floorDiv(context.originZ + context.depth - 1, CHUNK_SIZE);
    const std::uint16_t sand = static_cast<std::uint16_t>(block::Blocks::getId("sand"));
    const std::uint16_t chest = static_cast<std::uint16_t>(block::Blocks::getId("chest"));
    const std::uint16_t air = static_cast<std::uint16_t>(block::Blocks::getId("air"));
    const std::uint16_t water = static_cast<std::uint16_t>(block::Blocks::getId("water"));
    const std::uint16_t lava = static_cast<std::uint16_t>(block::Blocks::getId("lava"));
    const std::array<std::uint16_t, 5> supportBlocks = {
        static_cast<std::uint16_t>(block::Blocks::getId("sandstone")),
        static_cast<std::uint16_t>(block::Blocks::getId("stone")),
        static_cast<std::uint16_t>(block::Blocks::getId("andesite")),
        static_cast<std::uint16_t>(block::Blocks::getId("granite")),
        static_cast<std::uint16_t>(block::Blocks::getId("diorite"))
    };

    for (int chunkX = firstChunkX; chunkX <= lastChunkX; ++chunkX) {
        for (int chunkZ = firstChunkZ; chunkZ <= lastChunkZ; ++chunkZ) {
            const int worldX = chunkX * CHUNK_SIZE + 9;
            const int worldZ = chunkZ * CHUNK_SIZE + 9;
            const int localX = worldX - context.originX;
            const int localZ = worldZ - context.originZ;
            if (localX < 0 || localX >= context.width || localZ < 0 || localZ >= context.depth) continue;
            if (!isTreasureBiome(context.biomeAt(worldX, worldZ).name)) continue;

            gen::ChunkRandom structureRandom;
            structureRandom.setStructureSeed(context.worldSeed, chunkX, chunkZ, SEED_MODIFIER);
            if (structureRandom.nextFloat() >= 0.01f) continue;

            int y = Heightmap::getSurface(context.oceanFloor, localX, localZ, context.width);
            if (y < context.minY + 1 || y >= context.minY + context.height) continue;
            while (y > context.minY) {
                const std::size_t below =
                    (static_cast<std::size_t>(y - 1 - context.minY) * context.depth + localZ) * context.width + localX;
                const std::uint16_t support = context.blocks[below];
                if (std::find(supportBlocks.begin(), supportBlocks.end(), support) != supportBlocks.end()) break;
                --y;
            }
            if (y <= context.minY) continue;

            const std::size_t center =
                (static_cast<std::size_t>(y - context.minY) * context.depth + localZ) * context.width + localX;
            if (context.blocks[center] == air || context.blocks[center] == water || context.blocks[center] == lava) {
                context.blocks[center] = sand;
            }
            for (const auto& offset : std::array<std::array<int, 3>, 4>{{
                     {{1, 0, 0}}, {{-1, 0, 0}}, {{0, 0, 1}}, {{0, 0, -1}}}}) {
                const int x = localX + offset[0];
                const int z = localZ + offset[2];
                if (x < 0 || x >= context.width || z < 0 || z >= context.depth) continue;
                const std::size_t adjacent =
                    (static_cast<std::size_t>(y - context.minY) * context.depth + z) * context.width + x;
                const std::size_t adjacentBelow =
                    (static_cast<std::size_t>(y - 1 - context.minY) * context.depth + z) * context.width + x;
                if (context.blocks[adjacent] != air && context.blocks[adjacent] != water &&
                    context.blocks[adjacent] != lava) continue;
                const bool hasSupport = context.blocks[adjacentBelow] != air &&
                    context.blocks[adjacentBelow] != water && context.blocks[adjacentBelow] != lava;
                context.blocks[adjacent] = hasSupport ? sand : context.blocks[center];
            }
            setBlock(context, localX, y, localZ, chest);
            ChestLoot::record(context.dimension, context.originX + localX, y,
                              context.originZ + localZ,
                              "chests/buried_treasure", context.worldSeed);
        }
    }
}

} // namespace world::structure
