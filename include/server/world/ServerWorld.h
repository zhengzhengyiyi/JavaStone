#pragma once

#include "world/gen/chunk/ChunkGenerator.h"
#include "world/ChunkSerializer.h"

#include <memory>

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

private:
    std::int64_t seed_;
    std::unique_ptr<::world::gen::chunk::ChunkGenerator> chunkGenerator_;
};

} // namespace server::world
