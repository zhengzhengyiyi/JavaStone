#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <mutex>
#include <utility>

namespace world {

// Java ChunkStatus values used by LevelLoadingScreen's STATUS_TO_COLOR map.
// Order matches vanilla; None = no report yet (Java's null -> color 0).
enum class WorldGenStatus : int {
    None = -1,
    Empty,
    StructureStarts,
    StructureReferences,
    Biomes,
    Noise,
    Surface,
    Carvers,
    LiquidCarvers,
    Features,
    Light,
    Spawn,
    Heightmaps,
    Full,
};

// Port of net.minecraft.client.gui.WorldGenerationProgressTracker: a
// spawn-centered grid of per-chunk generation statuses that the loading
// screen renders as the colored chunk map. Fed by world/chunk generation
// code (which runs on worker threads), read by the render thread.
class WorldGenProgressTracker {
public:
    void start(int spawnChunkX, int spawnChunkZ, int radius);
    void stop();
    bool isActive() const { return active_; }

    // Record the furthest status reached by a chunk. Positions outside the
    // tracked grid are ignored (like Java's map lookup returning null).
    void setChunkStatus(int chunkX, int chunkZ, WorldGenStatus status);

    // Grid accessors matching WorldGenerationProgressTracker: cell (x, z)
    // in [0, size) maps to chunk spawn + (x - radius, z - radius).
    int getSize() const { return size_; }
    int getCenterSize() const { return centerSize_; }
    WorldGenStatus getChunkStatus(int x, int z) const;

    // Percentage of tracked chunks that reached Full (0-100).
    int getProgressPercentage() const;

private:
    int spawnX_ = 0;
    int spawnZ_ = 0;
    int radius_ = 0;
    int size_ = 0;
    int centerSize_ = 0;
    bool active_ = false;
    int total_ = 0;
    int done_ = 0;
    std::map<std::pair<int, int>, WorldGenStatus> statuses_;
    mutable std::mutex mutex_;
};

// Port of net.minecraft.server.WorldGenerationProgressLogger: a
// WorldGenerationProgressListener that logs spawn-prep progress to the
// server console — "menu.preparingSpawn" with the percentage every 500ms
// and the total elapsed time on stop.
class WorldGenerationProgressLogger {
public:
    explicit WorldGenerationProgressLogger(int radius);

    void start(int spawnChunkX, int spawnChunkZ);
    void setChunkStatus(int chunkX, int chunkZ, WorldGenStatus status);
    void stop();

    int getProgressPercentage() const;

private:
    int totalCount_ = 0;
    int generatedCount_ = 0;
    std::int64_t startTimeMs_ = 0;
    std::int64_t nextMessageTimeMs_ = INT64_MAX;
};

// The tracker for the world currently being prepared, or nullptr. Set by
// the client while a LevelLoadingScreen drives world entry; generation
// call sites report through this so no signatures need threading through
// every layer (mirrors Java's listener wired into the server).
WorldGenProgressTracker* activeWorldGenProgress();
void setActiveWorldGenProgress(WorldGenProgressTracker* tracker);

// The console logger for the world currently being prepared, or nullptr.
// Fed alongside activeWorldGenProgress() at the same call sites.
WorldGenerationProgressLogger* activeWorldGenProgressLogger();
void setActiveWorldGenProgressLogger(WorldGenerationProgressLogger* logger);

} // namespace world
