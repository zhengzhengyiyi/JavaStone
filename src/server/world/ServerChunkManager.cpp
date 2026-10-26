#include "server/world/ServerChunkManager.h"

#include <algorithm>

namespace server::world {

ServerChunkManager::ServerChunkManager(ServerWorld* serverWorld)
    : serverWorld_(serverWorld)
    , running_(false) {
}

ServerChunkManager::~ServerChunkManager() {
    stop();
}

void ServerChunkManager::requestChunksAroundPlayer(int playerChunkX, int playerChunkZ, int viewDistance) {
    if (!serverWorld_) return;

    // Clear previous sent chunks when moving to new area
    {
        std::lock_guard<std::mutex> lock(sentChunksMutex_);
        sentChunks_.clear();
    }

    // Add chunk requests in circular pattern (from center outward)
    // Collect all chunks within view distance, then sort by distance
    std::vector<ChunkRequest> requests;

    for (int dx = -viewDistance; dx <= viewDistance; ++dx) {
        for (int dz = -viewDistance; dz <= viewDistance; ++dz) {
            // Check if within circular view distance
            if (!::world::ChunkDistance::isWithinCircularViewDistance(dx, dz, viewDistance)) {
                continue;
            }

            int chunkX = playerChunkX + dx;
            int chunkZ = playerChunkZ + dz;

            ChunkRequest request;
            request.chunkX = chunkX;
            request.chunkZ = chunkZ;
            request.priority = dx * dx + dz * dz; // Use actual distance squared as priority

            requests.push_back(request);
        }
    }

    // Sort by priority (distance from center) - chunks closer to center load first
    std::sort(requests.begin(), requests.end(),
        [](const ChunkRequest& a, const ChunkRequest& b) {
            return a.priority < b.priority;
        });

    // Add sorted requests to queue
    std::lock_guard<std::mutex> lock(queueMutex_);
    for (const auto& request : requests) {
        chunkQueue_.push(request);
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
