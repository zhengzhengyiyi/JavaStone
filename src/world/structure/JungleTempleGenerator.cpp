#include "world/structure/JungleTempleGenerator.h"

#include "block/Blocks.h"
#include "world/ChestLoot.h"
#include "world/Heightmap.h"
#include "world/structure/StructureFeature.h"

#include <algorithm>
#include <string>

namespace world::structure {
namespace {

bool isJungle(const std::string& name) {
    return name == "jungle" || name == "jungle_hills" || name == "jungle_edge" ||
           name == "modified_jungle" || name == "modified_jungle_edge" ||
           name == "bamboo_jungle" || name == "bamboo_jungle_hills";
}

void setBlock(StructureContext& context, int x, int y, int z, std::uint16_t id) {
    if (x < 0 || x >= context.width || z < 0 || z >= context.depth ||
        y < context.minY || y >= context.minY + context.height) return;
    context.blocks[(static_cast<std::size_t>(y - context.minY) * context.depth + z) * context.width + x] = id;
}

} // namespace

void JungleTempleGenerator::generate(StructureContext& context) {
    constexpr int SPACING = 32;
    constexpr int SEPARATION = 8;
    constexpr int SEED_MODIFIER = 14357619;
    const int firstChunkX = StructureFeature::floorDiv(context.originX, 16) - 1;
    const int firstChunkZ = StructureFeature::floorDiv(context.originZ, 16) - 1;
    const int lastChunkX = StructureFeature::floorDiv(context.originX + context.width - 1, 16) + 1;
    const int lastChunkZ = StructureFeature::floorDiv(context.originZ + context.depth - 1, 16) + 1;
    const std::uint16_t cobblestone = static_cast<std::uint16_t>(block::Blocks::getId("cobblestone"));
    const std::uint16_t mossyCobblestone = static_cast<std::uint16_t>(block::Blocks::getId("mossy_cobblestone"));
    const std::uint16_t stoneStairs = static_cast<std::uint16_t>(block::Blocks::getId("cobblestone_stairs"));
    const std::uint16_t air = static_cast<std::uint16_t>(block::Blocks::getId("air"));
    const std::uint16_t chest = static_cast<std::uint16_t>(block::Blocks::getId("chest"));

    for (int chunkX = firstChunkX; chunkX <= lastChunkX; ++chunkX) {
        for (int chunkZ = firstChunkZ; chunkZ <= lastChunkZ; ++chunkZ) {
            const auto [startX, startZ] = StructureFeature::getSpacedStartChunk(
                context.worldSeed, chunkX, chunkZ, SPACING, SEPARATION, SEED_MODIFIER);
            if (startX != chunkX || startZ != chunkZ) continue;
            const int worldX = chunkX * 16;
            const int worldZ = chunkZ * 16;
            if (!isJungle(context.biomeAt(worldX + 9, worldZ + 9).name)) continue;
            const int x0 = worldX - context.originX;
            const int z0 = worldZ - context.originZ;
            int baseY = 0;
            int samples = 0;
            for (int z = 2; z <= 9; ++z) {
                for (int x = 2; x <= 9; ++x) {
                    const int sx = x0 + x;
                    const int sz = z0 + z;
                    if (sx < 0 || sx >= context.width || sz < 0 || sz >= context.depth) continue;
                    baseY += Heightmap::getSurface(context.worldSurface, sx, sz, context.width);
                    ++samples;
                }
            }
            if (samples == 0) continue;
            baseY = std::clamp(baseY / samples + 1, context.minY + 1, context.minY + context.height - 10);

            for (int y = 0; y <= 7; ++y) {
                const int inset = y / 2;
                for (int z = inset; z <= 14 - inset; ++z) {
                    for (int x = inset; x <= 11 - inset; ++x) {
                        const bool edge = x == inset || x == 11 - inset || z == inset || z == 14 - inset;
                        if (edge) {
                            const std::uint16_t material = ((x + z + y) % 3 == 0) ? mossyCobblestone : cobblestone;
                            setBlock(context, x0 + x, baseY + y, z0 + z, material);
                        } else if (y < 6) {
                            setBlock(context, x0 + x, baseY + y, z0 + z, air);
                        }
                    }
                }
            }
            for (int x = 4; x <= 7; ++x) {
                setBlock(context, x0 + x, baseY + 7, z0 + 7, stoneStairs);
            }
            setBlock(context, x0 + 5, baseY + 1, z0 + 5, chest);
            setBlock(context, x0 + 6, baseY + 1, z0 + 9, chest);
            ChestLoot::record(context.dimension, context.originX + x0 + 5,
                              baseY + 1, context.originZ + z0 + 5,
                              "chests/jungle_temple");
            ChestLoot::record(context.dimension, context.originX + x0 + 6,
                              baseY + 1, context.originZ + z0 + 9,
                              "chests/jungle_temple");
        }
    }
}

} // namespace world::structure
