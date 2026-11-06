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
    (void)moveDirX;
    (void)moveDirZ;

    // Build the set of chunks the client currently needs, in priority order
    // (concentric rings from the center outward, matching Java's pattern).
    std::vector<std::pair<std::pair<int, int>, int>> needed;
    std::set<std::pair<int, int>> neededSet;
    for (int orbit = 0; orbit <= viewDistance; ++orbit) {
        const int minDistSquared = (orbit > 0) ? (orbit - 1) * (orbit - 1) : 0;
        const int maxDistSquared = orbit * orbit;
        for (int dx = -orbit; dx <= orbit; ++dx) {
            for (int dz = -orbit; dz <= orbit; ++dz) {
                const int distanceSquared = dx * dx + dz * dz;
                if (distanceSquared < minDistSquared || distanceSquared > maxDistSquared) {
                    continue;
                }
                const auto coordinates = std::make_pair(playerChunkX + dx, playerChunkZ + dz);
                needed.emplace_back(coordinates, orbit);
                neededSet.insert(coordinates);
            }
        }
    }

    std::queue<ChunkRequest> fresh;
    {
        std::lock_guard<std::mutex> lock(sentChunksMutex_);
        // Forget chunks that fell out of view: if the player returns later the
        // client may have dropped them, so they must be sent again.
        for (auto it = sentChunks_.begin(); it != sentChunks_.end();) {
            it = neededSet.count(*it) ? std::next(it) : sentChunks_.erase(it);
        }
        for (const auto& [coordinates, orbit] : needed) {
            if (sentChunks_.count(coordinates) > 0) continue;
            fresh.push({coordinates.first, coordinates.second, orbit});
        }
    }

    // Replace the queue wholesale so stale requests from older positions do
    // not pile up; anything still needed is re-added above.
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        chunkQueue_ = std::move(fresh);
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
        if (!processQueue()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
    }
}

bool ServerChunkManager::processQueue() {
    ChunkRequest request;

    // Get next request from queue
    {
        std::lock_guard<std::mutex> lock(queueMutex_);
        if (chunkQueue_.empty()) {
            return false;
        }
        request = chunkQueue_.front();
        chunkQueue_.pop();
    }

    // Check if already sent
    {
        std::lock_guard<std::mutex> lock(sentChunksMutex_);
        if (sentChunks_.count({request.chunkX, request.chunkZ}) > 0) {
            return true;
        }
        sentChunks_.insert({request.chunkX, request.chunkZ});
    }

    // Generate chunk data in background (this is where the work happens).
    // wasCached tells the callback whether the world already had this chunk,
    // in which case the in-memory copy (which may hold player edits) wins
    // over anything on disk.
    std::vector<std::uint16_t> blocks;
    std::vector<std::uint8_t> biomes;
    const bool wasCached = serverWorld_->generateChunk(request.chunkX, request.chunkZ, blocks, biomes);

    // Send to client via callback
    if (chunkDataCallback_) {
        chunkDataCallback_(request.chunkX, request.chunkZ, blocks, biomes, wasCached);
    }
    return true;
}

bool ServerChunkManager::isWithinCircularDistance(int chunkX, int chunkZ, int centerX, int centerZ, int radius) {
    const int dx = chunkX - centerX;
    const int dz = chunkZ - centerZ;
    return ::world::ChunkDistance::isWithinCircularViewDistance(dx, dz, radius);
}

} // namespace server::world
