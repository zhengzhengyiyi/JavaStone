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
        // Warmup requests only populate the world cache — no chunk packet
        // is sent (used to pre-generate a portal destination before the
        // player arrives, so travel doesn't stall on generation).
        bool warmup = false;
    };

    // Callback receives the chunk data plus whether the chunk was already
    // present in the server world (true = cached, skip disk reload).
    using ChunkDataCallback = std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&, bool)>;

    ServerChunkManager(ServerWorld* serverWorld);
    ~ServerChunkManager();

    // Request chunks around player position
    void requestChunksAroundPlayer(int playerChunkX, int playerChunkZ, int viewDistance,
                                   double moveDirX, double moveDirZ);

    // Forget which chunks were already sent — the client drops its world
    // snapshot on dimension change, so everything must stream again.
    void clearSentChunks();

    // Queue background generation around a point WITHOUT marking chunks as
    // sent or replacing the pending request queue — for pre-warming a
    // dimension before the player travels there.
    void requestChunksWarmup(int centerChunkX, int centerChunkZ, int radius);

    // Set callback for when chunk data is ready to send
    void setChunkDataCallback(ChunkDataCallback callback);

    // Stop the background worker
    void stop();

private:
    void workerThread();
    // Returns false when the queue was empty.
    bool processQueue();
    bool isWithinCircularDistance(int chunkX, int chunkZ, int centerX, int centerZ, int radius);

    ServerWorld* serverWorld_;
    ChunkDataCallback chunkDataCallback_;

    std::queue<ChunkRequest> chunkQueue_;
    std::mutex queueMutex_;
    std::atomic<bool> running_;
    std::vector<std::thread> workerThreads_;

    // Track sent chunks to avoid duplicates
    std::mutex sentChunksMutex_;
    std::set<std::pair<int, int>> sentChunks_;

    // Serializes the whole request operation. requestChunksAroundPlayer
    // runs from multiple threads (animal thread during portal travel,
    // bridge server thread for client chunk requests); without this the
    // build-then-replace-queue sequence can interleave and drop chunks
    // that were never marked sent — permanent holes in the client world.
    std::mutex requestMutex_;

    // Chunk pipeline timing: generateChunk vs send-callback cost,
    // rolled up and logged every ~15s to isolate server-side slowness.
    std::mutex timingMutex_;
    std::int64_t timingGenUs_ = 0;
    std::int64_t timingSendUs_ = 0;
    std::int64_t timingChunks_ = 0;
    std::int64_t timingGenMaxUs_ = 0;
    std::int64_t timingSendMaxUs_ = 0;
    std::int64_t timingWindowStartMs_ = 0;
};

} // namespace server::world
