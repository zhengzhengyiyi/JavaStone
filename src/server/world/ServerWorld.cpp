#include "server/world/ServerWorld.h"
#include "world/ChunkSerializer.h"

namespace server::world {

ServerWorld::ServerWorld(std::int64_t seed) : seed_(seed) {
    // ChunkGenerator will be implemented later
}

void ServerWorld::generateChunk(int chunkX, int chunkZ,
                               std::vector<std::uint16_t>& blocks,
                               std::vector<std::uint8_t>& biomes) {
    // Use existing ChunkSerializer static methods for now
    // Generate blocks for a 16x16x256 chunk
    blocks = ::world::ChunkSerializer::generateBlockVolume(
        seed_, chunkX * 16, chunkZ * 16, 16, 16, 0, 256
    );
    // Generate biomes for a 16x16 chunk
    biomes = ::world::ChunkSerializer::generateBiomeMap(
        seed_, chunkX * 16, chunkZ * 16, 16, 16
    );
}

} // namespace server::world
