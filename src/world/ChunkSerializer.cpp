#include "world/ChunkSerializer.h"
#include "util/noise/NoiseSampler.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace world {
namespace {

enum class BlockId : int {
    Air = 0,
    Bedrock = 1,
    Stone = 2,
    Dirt = 3,
    Grass = 4,
    Water = 5
};

const char* blockName(BlockId id) {
    switch (id) {
        case BlockId::Bedrock: return "minecraft:bedrock";
        case BlockId::Stone: return "minecraft:stone";
        case BlockId::Dirt: return "minecraft:dirt";
        case BlockId::Grass: return "minecraft:grass_block";
        case BlockId::Water: return "minecraft:water";
        default: return "minecraft:air";
    }
}

int bitsPerBlockForPalette(int paletteSize) {
    int bits = 4;
    while ((1 << bits) < paletteSize) ++bits;
    return bits;
}

std::vector<std::int64_t> packBlockStates(const std::vector<int>& indices, int bitsPerBlock) {
    const int valuesPerLong = 64 / bitsPerBlock;
    std::vector<std::int64_t> data((indices.size() + valuesPerLong - 1) / valuesPerLong, 0);
    const std::int64_t mask = (1LL << bitsPerBlock) - 1LL;
    for (std::size_t i = 0; i < indices.size(); ++i) {
        const std::size_t longIndex = i / valuesPerLong;
        const int offset = static_cast<int>((i % valuesPerLong) * bitsPerBlock);
        data[longIndex] |= (static_cast<std::int64_t>(indices[i]) & mask) << offset;
    }
    return data;
}

nbt::CompoundTag makePaletteEntry(const char* name) {
    nbt::CompoundTag tag;
    tag.putString("Name", name);
    return tag;
}

int sampleHeight(util::noise::PerlinNoiseSampler& noise, int worldX, int worldZ) {
    const double value = noise.sample(worldX * 0.01, 0.0, worldZ * 0.01);
    int height = 64 + static_cast<int>(value * 24.0);
    return std::clamp(height, 8, 180);
}

}

nbt::CompoundTag ChunkSerializer::serializeGeneratedChunk(const util::math::ChunkPos& chunkPos, std::int64_t seed) {
    util::noise::PerlinNoiseSampler noise(seed, {0, 1});

    std::vector<BlockId> column(16 * 16 * 256, BlockId::Air);
    std::vector<std::int32_t> biomes(256, 1); // plains
    int maxSurface = 0;

    for (int localZ = 0; localZ < 16; ++localZ) {
        for (int localX = 0; localX < 16; ++localX) {
            const int worldX = chunkPos.getStartX() + localX;
            const int worldZ = chunkPos.getStartZ() + localZ;
            const int surface = sampleHeight(noise, worldX, worldZ);
            maxSurface = std::max(maxSurface, surface);

            for (int y = 0; y <= surface; ++y) {
                BlockId id = BlockId::Stone;
                if (y == 0) id = BlockId::Bedrock;
                else if (y >= surface - 3 && y < surface) id = BlockId::Dirt;
                else if (y == surface) id = surface < 63 ? BlockId::Dirt : BlockId::Grass;
                column[(y * 16 + localZ) * 16 + localX] = id;
            }
            if (surface < 62) {
                for (int y = surface + 1; y <= 62; ++y) {
                    column[(y * 16 + localZ) * 16 + localX] = BlockId::Water;
                }
            }
        }
    }

    nbt::ListTag sections(nbt::TagType::Compound);
    for (int sectionY = 0; sectionY < 16; ++sectionY) {
        const int yBase = sectionY * 16;
        bool empty = true;
        std::vector<int> indices(4096, 0);
        std::vector<BlockId> palette = {BlockId::Air};

        auto paletteIndex = [&](BlockId id) {
            for (std::size_t i = 0; i < palette.size(); ++i) {
                if (palette[i] == id) return static_cast<int>(i);
            }
            palette.push_back(id);
            return static_cast<int>(palette.size() - 1);
        };

        for (int y = 0; y < 16; ++y) {
            for (int z = 0; z < 16; ++z) {
                for (int x = 0; x < 16; ++x) {
                    const BlockId id = column[((yBase + y) * 16 + z) * 16 + x];
                    if (id != BlockId::Air) empty = false;
                    indices[(y * 16 + z) * 16 + x] = paletteIndex(id);
                }
            }
        }
        if (empty) continue;

        nbt::CompoundTag section;
        section.putByte("Y", static_cast<std::int8_t>(sectionY));

        nbt::ListTag paletteTag(nbt::TagType::Compound);
        for (BlockId id : palette) {
            paletteTag.add(makePaletteEntry(blockName(id)));
        }
        section.put("Palette", std::move(paletteTag));

        const int bits = bitsPerBlockForPalette(static_cast<int>(palette.size()));
        section.putLongArray("BlockStates", packBlockStates(indices, bits));
        sections.add(std::move(section));
    }

    nbt::CompoundTag level;
    level.putInt("xPos", chunkPos.x);
    level.putInt("zPos", chunkPos.z);
    level.putLong("LastUpdate", 0);
    level.putLong("InhabitedTime", 0);
    level.putString("Status", "full");
    level.put("Sections", std::move(sections));
    level.putIntArray("Biomes", biomes);
    level.putBoolean("isLightOn", true);

    level.put("TileEntities", nbt::ListTag(nbt::TagType::Compound));
    level.put("Entities", nbt::ListTag(nbt::TagType::Compound));
    level.put("TileTicks", nbt::ListTag(nbt::TagType::Compound));
    level.put("LiquidTicks", nbt::ListTag(nbt::TagType::Compound));
    level.put("PostProcessing", nbt::ListTag(nbt::TagType::List));

    nbt::CompoundTag heightmaps;
    // Minimal heightmap placeholders so loaders have the keys.
    heightmaps.putLongArray("MOTION_BLOCKING", std::vector<std::int64_t>(37, 0));
    heightmaps.putLongArray("MOTION_BLOCKING_NO_LEAVES", std::vector<std::int64_t>(37, 0));
    heightmaps.putLongArray("OCEAN_FLOOR", std::vector<std::int64_t>(37, 0));
    heightmaps.putLongArray("WORLD_SURFACE", std::vector<std::int64_t>(37, 0));
    level.put("Heightmaps", std::move(heightmaps));
    (void)maxSurface;

    nbt::CompoundTag root;
    root.putInt("DataVersion", 1976);
    root.put("Level", std::move(level));
    return root;
}

} // namespace world
