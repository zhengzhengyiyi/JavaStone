#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

namespace network { struct WorldSnapshot; }

namespace client {

// Owns the client-side chunk pipeline that used to live inside
// InGameScreen: the network chunk queue (pending + held + block/unload
// updates), the WorldSnapshot grid, recenter/rechunk decisions, and
// snapshot mutation (block writes, loaded-chunk application).
//
// InGameScreen keeps a const reference to snapshot() for all its read
// sites; every write goes through this class so revision bumps, dirty
// marking and dimension filtering stay in one place.
class ClientChunkManager {
public:
    struct LoadedChunk {
        int chunkX = 0;
        int chunkZ = 0;
        int dimension = 0;
        std::vector<std::uint16_t> blocks;
        std::vector<std::uint8_t> biomes;
    };
    struct BlockUpdate {
        int x = 0;
        int y = 0;
        int z = 0;
        std::uint16_t state = 0;
        int dimension = 0;
    };
    struct ChunkUnloadUpdate {
        int chunkX = 0;
        int chunkZ = 0;
    };

    // Producer side: network callbacks push here under mutex; tick()
    // drains on the client thread.
    struct Queue {
        std::mutex mutex;
        std::deque<LoadedChunk> chunks;
        // Chunks that arrived outside the current snapshot bounds. They are
        // held here (not cycled through `chunks`) and re-checked every tick —
        // unbounded requeue used to spin hundreds of stale entries forever.
        std::deque<LoadedChunk> heldChunks;
        std::deque<BlockUpdate> blockUpdates;
        std::deque<ChunkUnloadUpdate> chunkUnloadUpdates;
        // world::Dimension ordinal reported by DimensionChangeS2CPacket.
        std::optional<int> pendingDimension;
    };

    using SnapshotCallback = std::function<void(
        const std::shared_ptr<::network::WorldSnapshot>&)>;
    using RequestChunksCallback = std::function<void(double, double, int)>;
    using DirtyCallback = std::function<void(int, int)>;

    explicit ClientChunkManager(std::shared_ptr<::network::WorldSnapshot> snapshot);

    Queue& queue() noexcept { return queue_; }
    const std::shared_ptr<::network::WorldSnapshot>& snapshot() const noexcept {
        return snapshot_;
    }

    void setSnapshotCallback(SnapshotCallback callback) { onSnapshotChanged_ = std::move(callback); }
    void setRequestChunksCallback(RequestChunksCallback callback) { requestChunks_ = std::move(callback); }
    // (chunkX, chunkZ) — full 3x3 neighbour rebuild like Java's dirty sets.
    void setChunkDirtyCallback(DirtyCallback callback) { onChunkDirty_ = std::move(callback); }
    // (worldX, worldZ) — single-block edit plus edge-neighbour chunks.
    void setBlockDirtyCallback(DirtyCallback callback) { onBlockDirty_ = std::move(callback); }

    void setDimension(int dimension) { dimension_ = dimension; }
    std::optional<int> takePendingDimension();

    // Per-client-tick driver — replaces InGameScreen::maybeRechunk. Runs
    // the pending-snapshot check, expanded-snapshot preparation, queued
    // chunk application and the recenter/re-request decision.
    void tick(double playerX, double playerZ, int viewDistance, bool meshPending);

    void markViewDistanceChanged();
    void setInitialMeshSubmitted(bool submitted = true) { initialMeshSubmitted_ = submitted; }
    // Called when code outside the pipeline swaps/extends the snapshot
    // (initial world load): bumps revision, refreshes centre tracking and
    // forces a recenter check.
    void noteExternalSnapshot();
    // Dimension change: purge queued data for the old dimension, install
    // the 16x16 stub snapshot and reset pipeline flags so the next tick
    // rebuilds the full view. playerX/Z centre the stub on the player.
    void onDimensionChange(double playerX, double playerZ);

    void predictBlock(int x, int y, int z, std::uint16_t state);
    bool setBlock(int x, int y, int z, std::uint16_t state);
    void applyBlockUpdates();
    void applyChunkUnloadUpdates();

    std::uint64_t nextRevision() { return nextRevision_++; }

private:
    void runRechunk(double playerX, double playerZ, int viewDistance, bool meshPending);
    void prepareSnapshot(int centerChunkX, int centerChunkZ, int radius);
    void applyLoadedChunks(int viewDistance);

    Queue queue_;
    std::shared_ptr<::network::WorldSnapshot> snapshot_;

    int dimension_ = 0;
    std::future<bool> pendingSnapshot_;
    int pendingSnapshotViewDistance_ = 0;
    int pendingCenterChunkX_ = 0;
    int pendingCenterChunkZ_ = 0;
    int snapshotCentreX_ = 0;
    int snapshotCentreZ_ = 0;
    bool viewDistanceChanged_ = false;
    bool initialMeshSubmitted_ = false;
    bool expandedSnapshotPrepared_ = false;
    std::uint64_t nextRevision_ = 1;

    SnapshotCallback onSnapshotChanged_;
    RequestChunksCallback requestChunks_;
    DirtyCallback onChunkDirty_;
    DirtyCallback onBlockDirty_;
};

}
