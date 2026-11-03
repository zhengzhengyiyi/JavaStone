#pragma once

#include "world/gen/chunk/ChunkGenerator.h"
#include "world/ChunkSerializer.h"

#include <map>
#include <memory>
#include <mutex>

namespace server::world {

/**
 * Server-side world manager
 * Mirrors net.minecraft.server.world.ServerWorld
 */
class ServerWorld {
public:
    ServerWorld(std::int64_t seed);

    // Generate chunk data on server side
    void generateChunk(int chunkX, int chunkZ, 
                     std::vector<std::uint16_t>& blocks,
                     std::vector<std::uint8_t>& biomes);
    std::uint16_t getBlock(int x, int y, int z);
    bool setBlock(int x, int y, int z, std::uint16_t blockId);

private:
    struct ChunkData {
        std::vector<std::uint16_t> blocks;
        std::vector<std::uint8_t> biomes;
    };

    ChunkData& getOrCreateChunkLocked(int chunkX, int chunkZ);

    std::int64_t seed_;
    std::unique_ptr<::world::gen::chunk::ChunkGenerator> chunkGenerator_;
    std::mutex chunksMutex_;
    std::map<std::pair<int, int>, ChunkData> chunks_;
};

} // namespace server::world
