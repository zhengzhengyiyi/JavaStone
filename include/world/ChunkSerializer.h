#pragma once

#include <cstdint>
#include <vector>

namespace network { struct WorldSnapshot; }

namespace world {

/**
 * ChunkSerializer serializes generated terrain into block and biome arrays.
 * This mirrors the Java ChunkSerializer class from Minecraft.
 */
class ChunkSerializer {
public:
    static std::vector<std::uint8_t> serialize(const network::WorldSnapshot& snapshot,
                                               int chunkX, int chunkZ,
                                               std::int64_t lastUpdate = 0);
    static bool deserialize(const std::vector<std::uint8_t>& nbt,
                            int chunkX, int chunkZ,
                            network::WorldSnapshot& snapshot);
    static std::vector<std::uint16_t> generateBlockVolume(std::int64_t worldSeed, int originX, int originZ,
                                                          int width, int depth, int minY, int height);
    static std::vector<std::uint8_t> generateBiomeMap(std::int64_t worldSeed, int originX, int originZ,
                                                      int width, int depth);
    static int findSpawnHeight(std::int64_t worldSeed, int spawnX, int spawnZ);
};

} // namespace world
