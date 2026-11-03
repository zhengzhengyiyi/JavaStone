#include "server/world/ServerWorld.h"
#include "world/ChunkSerializer.h"

#include <cmath>

namespace server::world {

ServerWorld::ServerWorld(std::int64_t seed) : seed_(seed) {
    // ChunkGenerator will be implemented later
}

void ServerWorld::generateChunk(int chunkX, int chunkZ,
                               std::vector<std::uint16_t>& blocks,
                               std::vector<std::uint8_t>& biomes) {
    std::lock_guard<std::mutex> lock(chunksMutex_);
    ChunkData& chunk = getOrCreateChunkLocked(chunkX, chunkZ);
    blocks = chunk.blocks;
    biomes = chunk.biomes;
}

std::uint16_t ServerWorld::getBlock(int x, int y, int z) {
    if (y < 0 || y >= 256) return 0;
    const int chunkX = static_cast<int>(std::floor(x / 16.0));
    const int chunkZ = static_cast<int>(std::floor(z / 16.0));
    const int localX = x - chunkX * 16;
    const int localZ = z - chunkZ * 16;
    std::lock_guard<std::mutex> lock(chunksMutex_);
    const ChunkData& chunk = getOrCreateChunkLocked(chunkX, chunkZ);
    return chunk.blocks[(static_cast<std::size_t>(y) * 16 + localZ) * 16 + localX];
}

bool ServerWorld::setBlock(int x, int y, int z, std::uint16_t blockId) {
    if (y < 0 || y >= 256) return false;
    const int chunkX = static_cast<int>(std::floor(x / 16.0));
    const int chunkZ = static_cast<int>(std::floor(z / 16.0));
    const int localX = x - chunkX * 16;
    const int localZ = z - chunkZ * 16;
    std::lock_guard<std::mutex> lock(chunksMutex_);
    ChunkData& chunk = getOrCreateChunkLocked(chunkX, chunkZ);
    chunk.blocks[(static_cast<std::size_t>(y) * 16 + localZ) * 16 + localX] = blockId;
    return true;
}

ServerWorld::ChunkData& ServerWorld::getOrCreateChunkLocked(int chunkX, int chunkZ) {
    const auto key = std::make_pair(chunkX, chunkZ);
    auto [iterator, inserted] = chunks_.try_emplace(key);
    if (inserted) {
        iterator->second.blocks = ::world::ChunkSerializer::generateBlockVolume(
            seed_, chunkX * 16, chunkZ * 16, 16, 16, 0, 256);
        iterator->second.biomes = ::world::ChunkSerializer::generateBiomeMap(
            seed_, chunkX * 16, chunkZ * 16, 16, 16);
    }
    return iterator->second;
}

} // namespace server::world
