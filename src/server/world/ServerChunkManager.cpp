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
    // Held across the whole scan+replace so concurrent callers (animal
    // thread during portal travel, bridge server thread for client chunk
    // requests) cannot interleave and drop queued chunks.
    std::lock_guard<std::mutex> requestLock(requestMutex_);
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

    // Start worker threads if not running. Chunk generation is the
    // expensive part of world streaming (especially the Nether's 3-D
    // cave noise); a small pool keeps the initial view-distance catch-up
    // from monopolizing one core for tens of seconds after a dimension
    // change. Generation is thread-safe: TerrainSamplers are built per
    // call and the per-chunk caches are thread_local.
    if (!running_) {
        running_ = true;
        const unsigned count = std::max(2u, std::min(6u, std::thread::hardware_concurrency()));
        for (unsigned i = 0; i < count; ++i)
            workerThreads_.emplace_back(&ServerChunkManager::workerThread, this);
    }
}

void ServerChunkManager::setChunkDataCallback(ChunkDataCallback callback) {
    chunkDataCallback_ = std::move(callback);
}

void ServerChunkManager::stop() {
    running_ = false;
    for (auto& thread : workerThreads_) {
        if (thread.joinable()) thread.join();
    }
    workerThreads_.clear();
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

    // Warmup requests (pre-portal-travel terrain heating) must NOT touch
    // sentChunks_: they generate the chunk into the world cache without
    // streaming it. Marking them "sent" raced with the post-travel
    // clearSentChunks + re-stream and left permanent holes — chunks that
    // were generated but never sent to the client.
    if (!request.warmup) {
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

    // Send to client via callback (warmup requests only warm the world
    // cache — the player is still in the other dimension and would just
    // drop the packets).
    if (!request.warmup && chunkDataCallback_) {
        chunkDataCallback_(request.chunkX, request.chunkZ, blocks, biomes, wasCached);
    }
    if (request.warmup) {
        // Yield between warmup chunks: Nether generation is heavy enough
        // that back-to-back chunks on every worker starve the render
        // thread and the whole client freezes during the pre-travel pause.
        std::this_thread::sleep_for(std::chrono::milliseconds(8));
    }
    return true;
}

void ServerChunkManager::requestChunksWarmup(int centerChunkX, int centerChunkZ,
                                             int radius) {
    std::lock_guard<std::mutex> requestLock(requestMutex_);
    std::lock_guard<std::mutex> lock(queueMutex_);
    for (int dz = -radius; dz <= radius; ++dz) {
        for (int dx = -radius; dx <= radius; ++dx) {
            const int distanceSquared = dx * dx + dz * dz;
            if (distanceSquared > radius * radius) continue;
            chunkQueue_.push({centerChunkX + dx, centerChunkZ + dz,
                              distanceSquared, true});
        }
    }
}

void ServerChunkManager::clearSentChunks() {
    std::lock_guard<std::mutex> lock(sentChunksMutex_);
    sentChunks_.clear();
}

bool ServerChunkManager::isWithinCircularDistance(int chunkX, int chunkZ, int centerX, int centerZ, int radius) {
    const int dx = chunkX - centerX;
    const int dz = chunkZ - centerZ;
    return ::world::ChunkDistance::isWithinCircularViewDistance(dx, dz, radius);
}

} // namespace server::world
