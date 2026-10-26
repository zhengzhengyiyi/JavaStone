#include "server/world/ServerChunkManager.h"

namespace server::world {

ServerChunkManager::ServerChunkManager(ServerWorld* serverWorld)
    : serverWorld_(serverWorld)
    , running_(false) {
}

ServerChunkManager::~ServerChunkManager() {
    stop();
}

void ServerChunkManager::requestChunksAroundPlayer(int playerChunkX, int playerChunkZ, int viewDistance,
                                                   double moveDirX, double moveDirZ) {
    if (!serverWorld_) return;

    // Clear previous sent chunks when moving to new area
    {
        std::lock_guard<std::mutex> lock(sentChunksMutex_);
        sentChunks_.clear();
    }

    // Add chunk requests in concentric circles (from center outward)
    // This matches Java's circular chunk loading pattern
    // For each orbit, load chunks whose distance is between (orbit-1) and orbit
    for (int orbit = 0; orbit <= viewDistance; ++orbit) {
        const int minDistSquared = (orbit > 0) ? (orbit - 1) * (orbit - 1) : 0;
        const int maxDistSquared = orbit * orbit;

        // Iterate over a square area large enough to contain the circle
        for (int dx = -orbit; dx <= orbit; ++dx) {
            for (int dz = -orbit; dz <= orbit; ++dz) {
                // Calculate Euclidean distance squared
                const int distanceSquared = dx * dx + dz * dz;

                // Only include chunks within this orbit's ring
                if (distanceSquared < minDistSquared || distanceSquared > maxDistSquared) {
                    continue;
                }

                int chunkX = playerChunkX + dx;
                int chunkZ = playerChunkZ + dz;

                ChunkRequest request;
                request.chunkX = chunkX;
                request.chunkZ = chunkZ;
                request.priority = orbit; // Lower orbit = higher priority

                std::lock_guard<std::mutex> lock(queueMutex_);
                chunkQueue_.push(request);
            }
        }
    }

    // Start worker thread if not running
    if (!running_) {
        running_ = true;
        workerThread_ = std::thread(&ServerChunkManager::workerThread, this);
    }
}

void ServerChunkManager::setChunkDataCallback(ChunkDataCallback callback) {
    chunkDataCallback_ = std::move(callback);
}

void ServerChunkManager::stop() {
    running_ = false;
    if (workerThread_.joinable()) {
        workerThread_.join();
    }
}

void ServerChunkManager::workerThread() {
    while (running_) {
        processQueue();
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
}

void ServerChunkManager::processQueue() {
    ChunkRequest request;

    // Get next request from queue
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        if (chunkQueue_.empty()) {
            return;
        }
        request = chunkQueue_.front();
        chunkQueue_.pop();
    }

    // Check if already sent
    {
        std::lock_guard<std::mutex> lock(sentChunksMutex_);
        if (sentChunks_.count({request.chunkX, request.chunkZ}) > 0) {
            return;
        }
        sentChunks_.insert({request.chunkX, request.chunkZ});
    }

    // Generate chunk data in background (this is where the work happens)
    std::vector<std::uint16_t> blocks;
    std::vector<std::uint8_t> biomes;
    serverWorld_->generateChunk(request.chunkX, request.chunkZ, blocks, biomes);

    // Send to client via callback
    if (chunkDataCallback_) {
        chunkDataCallback_(request.chunkX, request.chunkZ, blocks, biomes);
    }
}

bool ServerChunkManager::isWithinCircularDistance(int chunkX, int chunkZ, int centerX, int centerZ, int radius) {
    const int dx = chunkX - centerX;
    const int dz = chunkZ - centerZ;
    return ::world::ChunkDistance::isWithinCircularViewDistance(dx, dz, radius);
}

} // namespace server::world
