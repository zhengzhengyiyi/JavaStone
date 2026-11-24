#include "world/structure/DesertTempleGenerator.h"

#include "block/Blocks.h"
#include "world/ChestLoot.h"
#include "world/Heightmap.h"
#include "world/structure/StructureFeature.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>

namespace world::structure {
namespace {

bool isDesertTempleBiome(const std::string& name) {
    return name == "desert" || name == "desert_hills" || name == "desert_lakes";
}

void setBlock(StructureContext& context, int x, int y, int z, std::uint16_t id) {
    if (x < 0 || x >= context.width || z < 0 || z >= context.depth ||
        y < context.minY || y >= context.minY + context.height) return;
    context.blocks[(static_cast<std::size_t>(y - context.minY) * context.depth + z) * context.width + x] = id;
}

} // namespace

void DesertTempleGenerator::generate(StructureContext& context) {
    constexpr int CHUNK_SIZE = 16;
    constexpr int SPACING = 32;
    constexpr int SEPARATION = 8;
    constexpr int SEED_MODIFIER = 14357617;
    const int firstChunkX = StructureFeature::floorDiv(context.originX, CHUNK_SIZE) - 1;
    const int firstChunkZ = StructureFeature::floorDiv(context.originZ, CHUNK_SIZE) - 1;
    const int lastChunkX = StructureFeature::floorDiv(context.originX + context.width - 1, CHUNK_SIZE) + 1;
    const int lastChunkZ = StructureFeature::floorDiv(context.originZ + context.depth - 1, CHUNK_SIZE) + 1;
    const std::uint16_t sandstone = static_cast<std::uint16_t>(block::Blocks::getId("sandstone"));
    const std::uint16_t cutSandstone = static_cast<std::uint16_t>(block::Blocks::getId("cut_sandstone"));
    const std::uint16_t chiseledSandstone = static_cast<std::uint16_t>(block::Blocks::getId("chiseled_sandstone"));
    const std::uint16_t orangeTerracotta = static_cast<std::uint16_t>(block::Blocks::getId("orange_terracotta"));
    const std::uint16_t blueTerracotta = static_cast<std::uint16_t>(block::Blocks::getId("blue_terracotta"));
    const std::uint16_t tnt = static_cast<std::uint16_t>(block::Blocks::getId("tnt"));
    const std::uint16_t air = static_cast<std::uint16_t>(block::Blocks::getId("air"));

    for (int chunkX = firstChunkX; chunkX <= lastChunkX; ++chunkX) {
        for (int chunkZ = firstChunkZ; chunkZ <= lastChunkZ; ++chunkZ) {
            const auto [startChunkX, startChunkZ] = StructureFeature::getSpacedStartChunk(
                context.worldSeed, chunkX, chunkZ, SPACING, SEPARATION, SEED_MODIFIER);
            if (chunkX != startChunkX || chunkZ != startChunkZ) continue;

            const int startWorldX = chunkX * CHUNK_SIZE;
            const int startWorldZ = chunkZ * CHUNK_SIZE;
            if (!isDesertTempleBiome(context.biomeAt(startWorldX + 9, startWorldZ + 9).name)) continue;

            const int structureX = startWorldX - context.originX;
            const int structureZ = startWorldZ - context.originZ;
            const int minX = std::max(0, structureX);
            const int minZ = std::max(0, structureZ);
            const int maxX = std::min(context.width, structureX + CHUNK_SIZE);
            const int maxZ = std::min(context.depth, structureZ + CHUNK_SIZE);
            if (minX >= maxX || minZ >= maxZ) continue;

            int baseY = 0;
            int surfaceSamples = 0;
            for (int z = minZ; z < maxZ; ++z) {
                for (int x = minX; x < maxX; ++x) {
                    const int worldX = context.originX + x;
                    const int worldZ = context.originZ + z;
                    if (worldX < startWorldX || worldX >= startWorldX + CHUNK_SIZE ||
                        worldZ < startWorldZ || worldZ >= startWorldZ + CHUNK_SIZE) continue;
                    baseY += Heightmap::getSurface(context.worldSurface, x, z, context.width);
                    ++surfaceSamples;
                }
            }
            if (surfaceSamples == 0) continue;
            baseY = std::clamp(baseY / surfaceSamples, context.minY + 1,
                               context.minY + context.height - 12);

            for (int z = minZ; z < maxZ; ++z) {
                for (int x = minX; x < maxX; ++x) {
                    const int localX = x - structureX;
                    const int localZ = z - structureZ;
                    const int edgeDistance = std::min({localX, localZ, 15 - localX, 15 - localZ});
                    const int rise = std::min(edgeDistance, 6);
                    for (int layer = 0; layer <= rise; ++layer) {
                        setBlock(context, x, baseY + layer, z, layer == rise ? cutSandstone : sandstone);
                    }
                    if (localX >= 5 && localX <= 10 && localZ >= 5 && localZ <= 10) {
                        setBlock(context, x, baseY - 1, z, orangeTerracotta);
                    }
                }
            }

            const int chamberY = baseY - 5;
            for (int z = 6; z <= 9; ++z) {
                for (int x = 6; x <= 9; ++x) {
                    setBlock(context, structureX + x, chamberY, structureZ + z, sandstone);
                    setBlock(context, structureX + x, chamberY + 1, structureZ + z, air);
                }
            }
            setBlock(context, structureX + 7, chamberY, structureZ + 7, tnt);
            setBlock(context, structureX + 8, chamberY, structureZ + 7, tnt);
            setBlock(context, structureX + 7, chamberY, structureZ + 8, tnt);
            setBlock(context, structureX + 8, chamberY, structureZ + 8, tnt);
            setBlock(context, structureX + 7, chamberY + 1, structureZ + 8, chiseledSandstone);
            setBlock(context, structureX + 8, chamberY + 1, structureZ + 8, blueTerracotta);

            const std::uint16_t chest = static_cast<std::uint16_t>(block::Blocks::getId("chest"));
            for (const auto [cx, cz] : {std::pair{6, 6}, {9, 6}, {6, 9}, {9, 9}}) {
                setBlock(context, structureX + cx, chamberY + 1, structureZ + cz, chest);
                ChestLoot::record(context.dimension, context.originX + structureX + cx,
                                  chamberY + 1, context.originZ + structureZ + cz,
                                  "chests/desert_pyramid");
            }
        }
    }
}

} // namespace world::structure
