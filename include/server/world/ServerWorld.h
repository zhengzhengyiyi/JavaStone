#pragma once

#include "world/gen/chunk/ChunkGenerator.h"
#include "world/ChunkSerializer.h"
#include "util/math/Box.h"
#include "network/Packets.h"

#include <map>
#include <memory>
#include <map>
#include <mutex>
#include <optional>
#include <utility>

namespace server::world {

/**
 * Server-side world manager
 * Mirrors net.minecraft.server.world.ServerWorld
 */
class ServerWorld {
public:
    struct DirtyChunkSnapshot {
        ::network::WorldSnapshot snapshot;
        std::map<std::pair<int, int>, std::uint64_t> chunkVersions;
    };

    ServerWorld(std::int64_t seed);

    // Generate chunk data on server side
    void generateChunk(int chunkX, int chunkZ, 
                     std::vector<std::uint16_t>& blocks,
                     std::vector<std::uint8_t>& biomes);
    std::uint16_t getBlock(int x, int y, int z);
    bool setBlock(int x, int y, int z, std::uint16_t blockId);
    void setChunkData(int chunkX, int chunkZ, std::vector<std::uint16_t> blocks,
                      std::vector<std::uint8_t> biomes);
    bool collides(const Math::Box& box);
    std::optional<::network::WorldSnapshot> createSnapshot() const;
    std::vector<DirtyChunkSnapshot> createDirtySnapshots() const;
    void acknowledgeSavedChunks(const std::map<std::pair<int, int>, std::uint64_t>& versions);

private:
    struct ChunkData {
        std::vector<std::uint16_t> blocks;
        std::vector<std::uint8_t> biomes;
    };

    ChunkData& getOrCreateChunkLocked(int chunkX, int chunkZ);

    std::int64_t seed_;
    std::unique_ptr<::world::gen::chunk::ChunkGenerator> chunkGenerator_;
    mutable std::mutex chunksMutex_;
    std::map<std::pair<int, int>, ChunkData> chunks_;
    std::map<std::pair<int, int>, std::uint64_t> dirtyChunks_;
    std::uint64_t chunkRevision_ = 0;
};

} // namespace server::world
