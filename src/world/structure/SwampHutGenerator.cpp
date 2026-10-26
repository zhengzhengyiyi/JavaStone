#include "world/structure/SwampHutGenerator.h"

#include "block/Blocks.h"
#include "world/Heightmap.h"
#include "world/structure/StructureFeature.h"

#include <algorithm>
#include <string>

namespace world::structure {
namespace {

bool isSwamp(const std::string& name) {
    return name == "swamp" || name == "swamp_hills";
}

void setBlock(StructureContext& context, int x, int y, int z, std::uint16_t id) {
    if (x < 0 || x >= context.width || z < 0 || z >= context.depth ||
        y < context.minY || y >= context.minY + context.height) return;
    context.blocks[(static_cast<std::size_t>(y - context.minY) * context.depth + z) * context.width + x] = id;
}

} // namespace

void SwampHutGenerator::generate(StructureContext& context) {
    constexpr int SPACING = 32;
    constexpr int SEPARATION = 8;
    constexpr int SEED_MODIFIER = 14357620;
    const int firstChunkX = StructureFeature::floorDiv(context.originX, 16) - 1;
    const int firstChunkZ = StructureFeature::floorDiv(context.originZ, 16) - 1;
    const int lastChunkX = StructureFeature::floorDiv(context.originX + context.width - 1, 16) + 1;
    const int lastChunkZ = StructureFeature::floorDiv(context.originZ + context.depth - 1, 16) + 1;
    const std::uint16_t sprucePlanks = static_cast<std::uint16_t>(block::Blocks::getId("spruce_planks"));
    const std::uint16_t oakLog = static_cast<std::uint16_t>(block::Blocks::getId("oak_log"));
    const std::uint16_t oakFence = static_cast<std::uint16_t>(block::Blocks::getId("oak_fence"));
    const std::uint16_t air = static_cast<std::uint16_t>(block::Blocks::getId("air"));
    const std::uint16_t craftingTable = static_cast<std::uint16_t>(block::Blocks::getId("crafting_table"));
    const std::uint16_t cauldron = static_cast<std::uint16_t>(block::Blocks::getId("cauldron"));

    for (int chunkX = firstChunkX; chunkX <= lastChunkX; ++chunkX) {
        for (int chunkZ = firstChunkZ; chunkZ <= lastChunkZ; ++chunkZ) {
            const auto [startX, startZ] = StructureFeature::getSpacedStartChunk(
                context.worldSeed, chunkX, chunkZ, SPACING, SEPARATION, SEED_MODIFIER);
            if (startX != chunkX || startZ != chunkZ) continue;
            const int worldX = chunkX * 16;
            const int worldZ = chunkZ * 16;
            if (!isSwamp(context.biomeAt(worldX + 9, worldZ + 9).name)) continue;
            const int x0 = worldX - context.originX;
            const int z0 = worldZ - context.originZ;
            int baseY = 0;
            int samples = 0;
            for (int z = 1; z <= 5; ++z) {
                for (int x = 1; x <= 5; ++x) {
                    const int sx = x0 + x;
                    const int sz = z0 + z;
                    if (sx < 0 || sx >= context.width || sz < 0 || sz >= context.depth) continue;
                    baseY += Heightmap::getSurface(context.worldSurface, sx, sz, context.width);
                    ++samples;
                }
            }
            if (samples == 0) continue;
            baseY = std::clamp(baseY / samples + 1, context.minY + 1, context.minY + context.height - 8);

            for (int x = 2; x <= 4; ++x) {
                for (int z : {2, 7}) {
                    for (int y = -1; y <= 3; ++y) setBlock(context, x0 + x, baseY + y, z0 + z, oakLog);
                }
            }
            for (int z = 2; z <= 7; ++z) {
                for (int x : {2, 4}) {
                    for (int y = 1; y <= 3; ++y) setBlock(context, x0 + x, baseY + y, z0 + z, sprucePlanks);
                }
            }
            for (int x = 2; x <= 4; ++x) {
                for (int y : {1, 4}) {
                    for (int z = 2; z <= 7; ++z) setBlock(context, x0 + x, baseY + y, z0 + z, sprucePlanks);
                }
            }
            for (int x = 2; x <= 4; ++x) {
                for (int z = 2; z <= 7; ++z) {
                    setBlock(context, x0 + x, baseY + 2, z0 + z, air);
                }
            }
            setBlock(context, x0 + 2, baseY + 3, z0 + 2, oakFence);
            setBlock(context, x0 + 3, baseY + 2, z0 + 5, craftingTable);
            setBlock(context, x0 + 4, baseY + 2, z0 + 5, cauldron);
        }
    }
}

} // namespace world::structure
