#include "client/ClientChunkManager.h"

#include "network/Packets.h"
#include "util/Logger.h"
#include "world/ChunkDistance.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>

namespace client {

namespace {
// JS_CHUNK_DEBUG=1 traces the full chunk pipeline (RX -> queue -> apply ->
// mesh) so missing/ghost chunks can be correlated end to end.
bool chunkTraceEnabled() {
    static const bool enabled = std::getenv("JS_CHUNK_DEBUG") != nullptr;
    return enabled;
}
}

ClientChunkManager::ClientChunkManager(std::shared_ptr<::network::WorldSnapshot> snapshot)
    : snapshot_(std::move(snapshot)) {}

std::optional<int> ClientChunkManager::takePendingDimension() {
    std::optional<int> pending;
    {
        std::lock_guard<std::mutex> lock(queue_.mutex);
        pending.swap(queue_.pendingDimension);
    }
    return pending;
}

void ClientChunkManager::markViewDistanceChanged() {
    viewDistanceChanged_ = true;
}

void ClientChunkManager::noteExternalSnapshot() {
    if (!snapshot_) return;
    snapshot_->revision = nextRevision_++;
    snapshotCentreX_ = snapshot_->originX + snapshot_->width / 2;
    snapshotCentreZ_ = snapshot_->originZ + snapshot_->depth / 2;
    viewDistanceChanged_ = true;
}

void ClientChunkManager::tick(double playerX, double playerZ, int viewDistance,
                        bool meshPending) {
    // Mirror of the old InGameScreen pre-block: a view-distance change
    // records the distance for the pending-snapshot check, forces one
    // recenter pass, then clears the flag.
    if (viewDistanceChanged_) {
        pendingSnapshotViewDistance_ = viewDistance;
        runRechunk(playerX, playerZ, viewDistance, meshPending);
        viewDistanceChanged_ = false;
    }
    runRechunk(playerX, playerZ, viewDistance, meshPending);
}

void ClientChunkManager::runRechunk(double playerX, double playerZ, int viewDistance,
                              bool meshPending) {
    if (pendingSnapshot_.valid() &&
        pendingSnapshot_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        if (!pendingSnapshot_.get()) {
            ::util::Logger::error("World", "Chunk loading failed");
            viewDistanceChanged_ = true;
        } else if (pendingSnapshotViewDistance_ != viewDistance) {
            viewDistanceChanged_ = true;
        }
    }

    if (initialMeshSubmitted_ && !expandedSnapshotPrepared_ && !meshPending) {
        const int radius = world::ChunkDistance::getServerWatchDistance(viewDistance);
        const int centerChunkX = static_cast<int>(std::floor(playerX / 16.0));
        const int centerChunkZ = static_cast<int>(std::floor(playerZ / 16.0));
        prepareSnapshot(centerChunkX, centerChunkZ, radius);
        expandedSnapshotPrepared_ = true;
        viewDistanceChanged_ = true;
    }

    if (expandedSnapshotPrepared_ && !meshPending) {
        applyLoadedChunks(viewDistance);
    }
    if (pendingSnapshot_.valid() || !expandedSnapshotPrepared_) return;

    const int watchDistance = world::ChunkDistance::getServerWatchDistance(viewDistance);
    const int centerChunkX = static_cast<int>(std::floor(playerX / 16.0));
    const int centerChunkZ = static_cast<int>(std::floor(playerZ / 16.0));
    const int dx = centerChunkX - pendingCenterChunkX_;
    const int dz = centerChunkZ - pendingCenterChunkZ_;
    const int recenterThreshold = std::max(1, watchDistance / 2);
    const bool shouldRecenter = std::abs(dx) >= recenterThreshold || std::abs(dz) >= recenterThreshold;
    const bool dimensionsChanged = snapshot_ &&
        snapshot_->width != (watchDistance * 2 + 1) * 16;
    if (!viewDistanceChanged_ && !shouldRecenter && !dimensionsChanged) return;

    // A long teleport (server moved us across the map) must recenter even
    // while chunks are still streaming in — otherwise the snapshot stays
    // centred on the old location, the player is outside its bounds, and
    // collision sees air everywhere so movement appears frozen/stuck. Chunks
    // that arrive early are preserved by heldChunks and promoted below.
    const bool longTeleport = std::abs(dx) >= watchDistance || std::abs(dz) >= watchDistance;
    if (!longTeleport) {
        std::lock_guard<std::mutex> lock(queue_.mutex);
        if (!queue_.chunks.empty()) return;
    }
    if (meshPending) return;

    prepareSnapshot(centerChunkX, centerChunkZ, watchDistance);
    // Request chunks from server instead of generating locally (async)
    if (requestChunks_) requestChunks_(playerX, playerZ, watchDistance);
}

void ClientChunkManager::prepareSnapshot(int centerChunkX, int centerChunkZ, int radius) {
    auto expanded = std::make_shared<::network::WorldSnapshot>();
    expanded->originX = (centerChunkX - radius) * 16;
    expanded->originZ = (centerChunkZ - radius) * 16;
    expanded->minY = 0;
    expanded->width = (radius * 2 + 1) * 16;
    expanded->depth = (radius * 2 + 1) * 16;
    expanded->height = 256;
    expanded->blocks.resize(static_cast<std::size_t>(expanded->width) * expanded->depth * expanded->height);
    expanded->biomes.resize(static_cast<std::size_t>(expanded->width) * expanded->depth);
    expanded->loadedChunks.assign(static_cast<std::size_t>(expanded->width / 16) * (expanded->depth / 16), 0);

    int droppedByRadius = 0;
    if (snapshot_ && !snapshot_->loadedChunks.empty()) {
        for (int oldChunkZ = 0; oldChunkZ < snapshot_->depth / 16; ++oldChunkZ) {
            for (int oldChunkX = 0; oldChunkX < snapshot_->width / 16; ++oldChunkX) {
                const std::size_t oldChunkIndex = static_cast<std::size_t>(oldChunkZ) * (snapshot_->width / 16) + oldChunkX;
                if (!snapshot_->loadedChunks[oldChunkIndex]) continue;
                const int worldChunkX = snapshot_->originX / 16 + oldChunkX;
                const int worldChunkZ = snapshot_->originZ / 16 + oldChunkZ;
                const int distanceX = worldChunkX - centerChunkX;
                const int distanceZ = worldChunkZ - centerChunkZ;
                if (!world::ChunkDistance::isWithinCircularViewDistance(distanceX, distanceZ, radius)) {
                    ++droppedByRadius;
                    continue;
                }
                const int newChunkX = worldChunkX - expanded->originX / 16;
                const int newChunkZ = worldChunkZ - expanded->originZ / 16;
                if (newChunkX < 0 || newChunkX >= expanded->width / 16 ||
                    newChunkZ < 0 || newChunkZ >= expanded->depth / 16) continue;
                const std::size_t newChunkIndex = static_cast<std::size_t>(newChunkZ) *
                    (expanded->width / 16) + newChunkX;
                expanded->loadedChunks[newChunkIndex] = 1;
                // Copy row-by-row (16 blocks per row) instead of per-block
                // getBlock calls; recenters copy hundreds of chunks.
                for (int y = 0; y < 256; ++y) {
                    for (int z = 0; z < 16; ++z) {
                        const std::uint16_t* source = &snapshot_->blocks[
                            (static_cast<std::size_t>(y) * snapshot_->depth + oldChunkZ * 16 + z) *
                            snapshot_->width + oldChunkX * 16];
                        std::uint16_t* destination = &expanded->blocks[
                            (static_cast<std::size_t>(y) * expanded->depth + newChunkZ * 16 + z) *
                            expanded->width + newChunkX * 16];
                        std::memcpy(destination, source, 16 * sizeof(std::uint16_t));
                    }
                }
                for (int z = 0; z < 16; ++z) {
                    std::memcpy(&expanded->biomes[static_cast<std::size_t>(newChunkZ * 16 + z) * expanded->width +
                                           newChunkX * 16],
                                &snapshot_->biomes[static_cast<std::size_t>(oldChunkZ * 16 + z) * snapshot_->width +
                                                   oldChunkX * 16],
                                16 * sizeof(std::uint8_t));
                }
            }
        }
    }
    expanded->revision = nextRevision_++;
    snapshot_ = std::move(expanded);
    if (chunkTraceEnabled() && droppedByRadius > 0) {
        ::util::Logger::debug("ChunkNet",
            "RECENTER dropped " + std::to_string(droppedByRadius) +
            " out-of-radius chunk(s) — server will resend if they re-enter view");
    }
    if (onSnapshotChanged_) onSnapshotChanged_(snapshot_);
    snapshotCentreX_ = centerChunkX * 16;
    snapshotCentreZ_ = centerChunkZ * 16;
    pendingCenterChunkX_ = centerChunkX;
    pendingCenterChunkZ_ = centerChunkZ;
}

void ClientChunkManager::applyLoadedChunks(int viewDistance) {
    // Drop every chunk queued for a dimension that is neither current nor
    // pending — they can arrive late from a previous dimension's chunk
    // manager. Chunks for the PENDING dimension must be kept: the server
    // starts streaming the destination dimension immediately, so its
    // packets reach this queue before pendingDimension flips dimension_,
    // and erasing them here left the first view of a new dimension
    // permanently holey (ghost chunks the player falls through).
    {
        std::lock_guard<std::mutex> lock(queue_.mutex);
        const int keepDimension = queue_.pendingDimension.value_or(dimension_);
        auto& queued = queue_.chunks;
        const auto before = queued.size();
        queued.erase(std::remove_if(queued.begin(), queued.end(),
            [this, keepDimension](const LoadedChunk& chunk) {
                return chunk.dimension != dimension_ && chunk.dimension != keepDimension;
            }),
            queued.end());
        if (chunkTraceEnabled() && queued.size() != before) {
            ::util::Logger::debug("ChunkNet",
                "PREFILTER dropped " + std::to_string(before - queued.size()) +
                " stale-dimension chunk(s) (current=" + std::to_string(dimension_) +
                " pending=" + (queue_.pendingDimension ?
                    std::to_string(*queue_.pendingDimension) : "none") + ")");
        }
    }
    // Promote held chunks that are now inside the snapshot (recenters and
    // dimension changes move the bounds under them). Chunks absurdly far
    // from the snapshot centre are dropped — the server erases them from
    // sentChunks_ once they leave its needed-set and resends on approach.
    if (snapshot_) {
        const int snapCenterX = snapshot_->originX / 16 + snapshot_->width / 32;
        const int snapCenterZ = snapshot_->originZ / 16 + snapshot_->depth / 32;
        const int farMargin =
            world::ChunkDistance::getServerWatchDistance(viewDistance) * 4;
        int promoted = 0, droppedFar = 0, stillHeld = 0;
        {
            std::lock_guard<std::mutex> lock(queue_.mutex);
            auto& held = queue_.heldChunks;
            for (auto it = held.begin(); it != held.end();) {
                const int lx = it->chunkX * 16 - snapshot_->originX;
                const int lz = it->chunkZ * 16 - snapshot_->originZ;
                const bool inBounds = lx >= 0 && lz >= 0 &&
                    lx + 16 <= snapshot_->width && lz + 16 <= snapshot_->depth &&
                    it->blocks.size() == 16 * 16 * 256;
                if (inBounds && it->dimension == static_cast<std::uint8_t>(dimension_)) {
                    queue_.chunks.push_back(std::move(*it));
                    it = held.erase(it);
                    ++promoted;
                    continue;
                }
                const int ddx = it->chunkX - snapCenterX;
                const int ddz = it->chunkZ - snapCenterZ;
                if (ddx * ddx + ddz * ddz > farMargin * farMargin) {
                    if (chunkTraceEnabled()) {
                        ::util::Logger::debug("ChunkNet",
                            "DROP held-far dim=" + std::to_string(it->dimension) +
                            " chunk=" + std::to_string(it->chunkX) + "," +
                            std::to_string(it->chunkZ));
                    }
                    it = held.erase(it);
                    ++droppedFar;
                    continue;
                }
                ++it;
            }
            stillHeld = static_cast<int>(held.size());
        }
        if (chunkTraceEnabled() && (promoted > 0 || droppedFar > 0)) {
            ::util::Logger::debug("ChunkNet",
                "HELD scan: promoted=" + std::to_string(promoted) +
                " droppedFar=" + std::to_string(droppedFar) +
                " stillHeld=" + std::to_string(stillHeld));
        }
    }
    // Apply several queued chunks per tick so a fresh view distance fills in
    // quickly instead of one chunk every 50 ms.
    bool changed = false;
    for (int count = 0; count < 16; ++count) {
        LoadedChunk chunk;
        {
            std::lock_guard<std::mutex> lock(queue_.mutex);
            if (queue_.chunks.empty()) break;
            chunk = std::move(queue_.chunks.front());
            queue_.chunks.pop_front();
        }
        // Chunks for another dimension are held, not dropped: on a
        // dimension change the server starts streaming the destination
        // dimension immediately, so its packets can reach this queue before
        // pendingDimension flips dimension_ — discarding them here left the
        // first view of a new dimension permanently holey. Genuinely stale
        // chunks are purged by the dimension-change handler's queue filter.
        if (chunk.dimension != dimension_) {
            if (chunkTraceEnabled()) {
                ::util::Logger::debug("ChunkNet",
                    "HOLD dim=" + std::to_string(chunk.dimension) +
                    " (current=" + std::to_string(dimension_) + ") chunk=" +
                    std::to_string(chunk.chunkX) + "," + std::to_string(chunk.chunkZ));
            }
            std::lock_guard<std::mutex> lock(queue_.mutex);
            queue_.heldChunks.push_back(std::move(chunk));
            continue;
        }
        const int localX = chunk.chunkX * 16 - snapshot_->originX;
        const int localZ = chunk.chunkZ * 16 - snapshot_->originZ;
        if (localX < 0 || localZ < 0 || localX + 16 > snapshot_->width || localZ + 16 > snapshot_->depth ||
            chunk.blocks.size() != 16 * 16 * 256) {
            // Out-of-bounds or malformed chunks are HELD, not cycled: packets
            // legitimately arrive while the snapshot is still recentering
            // (or during the 16x16 stub after a dimension change), and the
            // server marks them "sent" so they must not be lost. Held chunks
            // are re-checked every tick below and promoted once in bounds —
            // far ones are dropped since the server resends on re-entry.
            if (chunk.blocks.size() == 16 * 16 * 256 &&
                chunk.dimension == dimension_) {
                if (chunkTraceEnabled()) {
                    ::util::Logger::debug("ChunkNet",
                        "HOLD oob dim=" + std::to_string(chunk.dimension) +
                        " chunk=" + std::to_string(chunk.chunkX) + "," +
                        std::to_string(chunk.chunkZ));
                }
                std::lock_guard<std::mutex> lock(queue_.mutex);
                queue_.heldChunks.push_back(std::move(chunk));
            }
            if (chunkTraceEnabled() && chunk.blocks.size() != 16 * 16 * 256 &&
                chunk.dimension == dimension_) {
                ::util::Logger::debug("ChunkNet",
                    "DROP bad-size dim=" + std::to_string(chunk.dimension) +
                    " chunk=" + std::to_string(chunk.chunkX) + "," +
                    std::to_string(chunk.chunkZ) +
                    " blocks=" + std::to_string(chunk.blocks.size()));
            }
            continue;
        }
        // The server already merged disk state into the chunk data it sent;
        // reloading from disk here would only risk reverting newer edits.
        {
            std::lock_guard<std::mutex> lock(*snapshot_->blocksMutex);
            for (int y = 0; y < 256; ++y) {
                for (int z = 0; z < 16; ++z) {
                    const std::size_t destination =
                        (static_cast<std::size_t>(y) * snapshot_->depth + localZ + z) * snapshot_->width + localX;
                    const std::size_t source = (static_cast<std::size_t>(y) * 16 + z) * 16;
                    std::copy_n(chunk.blocks.begin() + source, 16, snapshot_->blocks.begin() + destination);
                }
            }
        }
        if (chunk.biomes.size() == 256) {
            for (int z = 0; z < 16; ++z) {
                std::copy_n(chunk.biomes.begin() + z * 16, 16,
                            snapshot_->biomes.begin() + static_cast<std::size_t>(localZ + z) * snapshot_->width + localX);
            }
        }
        const std::size_t chunkIndex = static_cast<std::size_t>(localZ / 16) * (snapshot_->width / 16) + localX / 16;
        snapshot_->loadedChunks[chunkIndex] = 1;
        if (onChunkDirty_) onChunkDirty_(chunk.chunkX, chunk.chunkZ);
        if (chunkTraceEnabled()) {
            ::util::Logger::debug("ChunkNet",
                "APPLY dim=" + std::to_string(chunk.dimension) + " chunk=" +
                std::to_string(chunk.chunkX) + "," + std::to_string(chunk.chunkZ));
        }
        changed = true;
    }
    if (changed) {
        // Structures (villages etc.) are already baked into the chunks the
        // server sends — re-running VillageGenerator here stamped templates
        // over the whole snapshot once per applied chunk, which dominated
        // chunk-load time.
        snapshot_->revision = nextRevision_++;
    }
}

void ClientChunkManager::predictBlock(int x, int y, int z, std::uint16_t state) {
    if (!snapshot_) return;
    const int localX = x - snapshot_->originX;
    const int localZ = z - snapshot_->originZ;
    if (localX < 0 || localX >= snapshot_->width || localZ < 0 || localZ >= snapshot_->depth ||
        y < snapshot_->minY || y >= snapshot_->minY + snapshot_->height) return;
    const std::size_t index = (static_cast<std::size_t>(y - snapshot_->minY) * snapshot_->depth + localZ) *
                              snapshot_->width + localX;
    if (snapshot_->blocks[index] == state) return;
    {
        std::lock_guard<std::mutex> lock(*snapshot_->blocksMutex);
        snapshot_->blocks[index] = state;
    }
    if (onBlockDirty_) onBlockDirty_(x, z);
    snapshot_->revision = nextRevision_++;
}

bool ClientChunkManager::setBlock(int x, int y, int z, std::uint16_t blockId) {
    if (!snapshot_) return false;
    const int localX = x - snapshot_->originX;
    const int localZ = z - snapshot_->originZ;
    if (localX < 0 || localX >= snapshot_->width || localZ < 0 || localZ >= snapshot_->depth ||
        y < snapshot_->minY || y >= snapshot_->minY + snapshot_->height) return false;
    const std::size_t index = (static_cast<std::size_t>(y - snapshot_->minY) * snapshot_->depth + localZ) *
                              snapshot_->width + localX;
    {
        std::lock_guard<std::mutex> lock(*snapshot_->blocksMutex);
        snapshot_->blocks[index] = blockId;
    }
    if (onBlockDirty_) onBlockDirty_(x, z);
    snapshot_->revision = nextRevision_++;
    return true;
}

void ClientChunkManager::applyBlockUpdates() {
    if (!snapshot_) return;
    std::deque<BlockUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(queue_.mutex);
        updates.swap(queue_.blockUpdates);
    }
    bool changed = false;
    for (const auto& update : updates) {
        if (update.dimension != dimension_) continue;
        const int localX = update.x - snapshot_->originX;
        const int localZ = update.z - snapshot_->originZ;
        if (localX < 0 || localX >= snapshot_->width || localZ < 0 || localZ >= snapshot_->depth ||
            update.y < snapshot_->minY || update.y >= snapshot_->minY + snapshot_->height) continue;
        const std::size_t index = (static_cast<std::size_t>(update.y - snapshot_->minY) * snapshot_->depth + localZ) *
                                  snapshot_->width + localX;
        if (snapshot_->blocks[index] == update.state) continue;
        {
            std::lock_guard<std::mutex> lock(*snapshot_->blocksMutex);
            snapshot_->blocks[index] = update.state;
        }
        if (onBlockDirty_) onBlockDirty_(update.x, update.z);
        changed = true;
    }
    if (changed) snapshot_->revision = nextRevision_++;
}

void ClientChunkManager::applyChunkUnloadUpdates() {
    std::deque<ChunkUnloadUpdate> updates;
    {
        std::lock_guard<std::mutex> lock(queue_.mutex);
        updates.swap(queue_.chunkUnloadUpdates);
    }
    if (!snapshot_) return;
    const int columns = snapshot_->width / 16;
    const int rows = snapshot_->depth / 16;
    const int originChunkX = snapshot_->originX / 16;
    const int originChunkZ = snapshot_->originZ / 16;
    bool changed = false;
    for (const auto& update : updates) {
        const int localX = update.chunkX - originChunkX;
        const int localZ = update.chunkZ - originChunkZ;
        if (localX < 0 || localZ < 0 || localX >= columns || localZ >= rows) continue;
        const std::size_t index = static_cast<std::size_t>(localZ) * columns + localX;
        if (index >= snapshot_->loadedChunks.size() || !snapshot_->loadedChunks[index]) continue;
        // loadedChunks gates both the mesh builder and collision — clearing
        // the flag unloads render + physics without touching block data.
        snapshot_->loadedChunks[index] = 0;
        if (onBlockDirty_) onBlockDirty_(update.chunkX * 16, update.chunkZ * 16);
        changed = true;
    }
    if (changed) snapshot_->revision = nextRevision_++;
}

void ClientChunkManager::onDimensionChange(double playerX, double playerZ) {
    {
        std::lock_guard<std::mutex> lock(queue_.mutex);
        // Chunk packets for the NEW dimension can already be queued — the
        // server starts streaming the moment it sends this packet, and the
        // bridge delivers them before this tick runs. Keep them (they are
        // applied right after the snapshot is rebuilt); only drop chunks
        // streamed for the old dimension.
        const int newDimension = dimension_;
        auto& queuedChunks = queue_.chunks;
        const auto queuedBefore = queuedChunks.size();
        queuedChunks.erase(std::remove_if(queuedChunks.begin(), queuedChunks.end(),
            [newDimension](const LoadedChunk& chunk) { return chunk.dimension != newDimension; }),
            queuedChunks.end());
        if (chunkTraceEnabled() && queuedChunks.size() != queuedBefore) {
            ::util::Logger::debug("ChunkNet",
                "DIMCHANGE kept " + std::to_string(queuedChunks.size()) +
                " new-dimension queued chunk(s), dropped " +
                std::to_string(queuedBefore - queuedChunks.size()));
        }
        auto& heldChunks = queue_.heldChunks;
        const auto heldBefore = heldChunks.size();
        heldChunks.erase(std::remove_if(heldChunks.begin(), heldChunks.end(),
            [newDimension](const LoadedChunk& chunk) { return chunk.dimension != newDimension; }),
            heldChunks.end());
        if (chunkTraceEnabled() && heldChunks.size() != heldBefore) {
            ::util::Logger::debug("ChunkNet",
                "DIMCHANGE also purged " +
                std::to_string(heldBefore - heldChunks.size()) +
                " held old-dimension chunk(s)");
        }
        auto& queuedBlockUpdates = queue_.blockUpdates;
        queuedBlockUpdates.erase(std::remove_if(queuedBlockUpdates.begin(), queuedBlockUpdates.end(),
            [newDimension](const BlockUpdate& update) { return update.dimension != newDimension; }),
            queuedBlockUpdates.end());
    }

    // Replace the snapshot with an empty one centred on the player so
    // runRechunk() re-requests the destination dimension's terrain.
    auto empty = std::make_shared<::network::WorldSnapshot>();
    empty->minY = 0;
    empty->width = 16;
    empty->depth = 16;
    empty->height = 256;
    empty->blocks.assign(16u * 16u * 256u, 0);
    empty->biomes.assign(16u * 16u, 0);
    empty->loadedChunks.assign(1, 0);
    empty->revision = nextRevision_++;
    snapshot_ = std::move(empty);
    if (onSnapshotChanged_) onSnapshotChanged_(snapshot_);
    const int centerChunkX = static_cast<int>(std::floor(playerX / 16.0));
    const int centerChunkZ = static_cast<int>(std::floor(playerZ / 16.0));
    snapshotCentreX_ = centerChunkX * 16;
    snapshotCentreZ_ = centerChunkZ * 16;
    pendingCenterChunkX_ = centerChunkX;
    pendingCenterChunkZ_ = centerChunkZ;
    // Leave expandedSnapshotPrepared_ false so runRechunk() builds the
    // FULL view-distance snapshot before applyLoadedChunks accepts any
    // chunk. Marking it prepared here used to leave a 16x16 stub in place:
    // every streamed chunk outside the center cell was discarded by the
    // bounds check, and since the server never resends "sent" chunks the
    // destination dimension kept permanent holes until rejoin.
    expandedSnapshotPrepared_ = false;
    initialMeshSubmitted_ = true;
    viewDistanceChanged_ = true;
}

}
