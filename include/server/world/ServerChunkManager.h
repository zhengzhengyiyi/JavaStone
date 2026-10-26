#pragma once

#include "server/world/ServerWorld.h"
#include "world/ChunkDistance.h"

#include <atomic>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <queue>
#include <set>
#include <thread>
#include <utility>
#include <vector>

namespace server::world {

/**
 * Server-side chunk manager
 * Mirrors net.minecraft.server.world.ServerChunkManager
 * Manages chunk loading and sending to clients in the background
 */
class ServerChunkManager {
public:
    struct ChunkRequest {
        int chunkX;
        int chunkZ;
        int priority; // Lower = higher priority (center chunks first)
    };

    using ChunkDataCallback = std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&)>;

    ServerChunkManager(ServerWorld* serverWorld);
    ~ServerChunkManager();

    // Request chunks around player position
    void requestChunksAroundPlayer(int playerChunkX, int playerChunkZ, int viewDistance,
                                   double moveDirX, double moveDirZ);

    // Set callback for when chunk data is ready to send
    void setChunkDataCallback(ChunkDataCallback callback);

    // Stop the background worker
    void stop();

private:
    void workerThread();
    void processQueue();
    bool isWithinCircularDistance(int chunkX, int chunkZ, int centerX, int centerZ, int radius);

    ServerWorld* serverWorld_;
    ChunkDataCallback chunkDataCallback_;

    std::queue<ChunkRequest> chunkQueue_;
    std::mutex queueMutex_;
    std::atomic<bool> running_;
    std::thread workerThread_;

    // Track sent chunks to avoid duplicates
    std::mutex sentChunksMutex_;
    std::set<std::pair<int, int>> sentChunks_;
};

} // namespace server::world
