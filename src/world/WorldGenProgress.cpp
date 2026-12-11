#include "world/WorldGenProgress.h"

#include "util/Logger.h"
#include "util/text/TranslationStorage.h"

#include <algorithm>
#include <chrono>

namespace world {

void WorldGenProgressTracker::start(int spawnChunkX, int spawnChunkZ, int radius) {
    std::lock_guard<std::mutex> lock(mutex_);
    spawnX_ = spawnChunkX;
    spawnZ_ = spawnChunkZ;
    // Java: radius arg + ChunkStatus.getMaxTargetGenerationRadius(); our
    // generation has no separate target radius, so use it directly.
    radius_ = radius;
    centerSize_ = radius * 2 + 1;
    size_ = radius_ * 2 + 1;
    statuses_.clear();
    total_ = 0;
    done_ = 0;
    active_ = true;
}

void WorldGenProgressTracker::stop() {
    std::lock_guard<std::mutex> lock(mutex_);
    active_ = false;
}

void WorldGenProgressTracker::setChunkStatus(int chunkX, int chunkZ, WorldGenStatus status) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_) return;
    const int dx = chunkX - spawnX_;
    const int dz = chunkZ - spawnZ_;
    if (dx < -radius_ || dx > radius_ || dz < -radius_ || dz > radius_) return;
    const auto key = std::make_pair(chunkX, chunkZ);
    const auto it = statuses_.find(key);
    if (it == statuses_.end()) {
        ++total_;
        if (status == WorldGenStatus::Full) ++done_;
    } else {
        if (it->second == WorldGenStatus::Full && status != WorldGenStatus::Full) {
            // Statuses only move forward in Java's pipeline; guard anyway.
        } else if (it->second != WorldGenStatus::Full && status == WorldGenStatus::Full) {
            ++done_;
        }
    }
    statuses_[key] = status;
}

WorldGenStatus WorldGenProgressTracker::getChunkStatus(int x, int z) const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!active_ || x < 0 || z < 0 || x >= size_ || z >= size_) {
        return WorldGenStatus::None;
    }
    const int chunkX = spawnX_ + x - radius_;
    const int chunkZ = spawnZ_ + z - radius_;
    const auto it = statuses_.find({chunkX, chunkZ});
    return it == statuses_.end() ? WorldGenStatus::None : it->second;
}

int WorldGenProgressTracker::getProgressPercentage() const {
    std::lock_guard<std::mutex> lock(mutex_);
    if (total_ <= 0) return 0;
    return std::min(100, done_ * 100 / total_);
}

namespace {
std::atomic<WorldGenProgressTracker*> g_activeProgress{nullptr};
std::atomic<WorldGenerationProgressLogger*> g_activeLogger{nullptr};
}

WorldGenProgressTracker* activeWorldGenProgress() {
    return g_activeProgress.load(std::memory_order_acquire);
}

void setActiveWorldGenProgress(WorldGenProgressTracker* tracker) {
    g_activeProgress.store(tracker, std::memory_order_release);
}

WorldGenerationProgressLogger* activeWorldGenProgressLogger() {
    return g_activeLogger.load(std::memory_order_acquire);
}

void setActiveWorldGenProgressLogger(WorldGenerationProgressLogger* logger) {
    g_activeLogger.store(logger, std::memory_order_release);
}

// ---- WorldGenerationProgressLogger (Java port) -------------------------

namespace {

std::int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

} // namespace

WorldGenerationProgressLogger::WorldGenerationProgressLogger(int radius) {
    // Java: int i = radius * 2 + 1; totalCount = i * i.
    const int side = radius * 2 + 1;
    totalCount_ = side * side;
}

void WorldGenerationProgressLogger::start(int /*spawnChunkX*/, int /*spawnChunkZ*/) {
    startTimeMs_ = nowMs();
    nextMessageTimeMs_ = startTimeMs_;
}

void WorldGenerationProgressLogger::setChunkStatus(int /*chunkX*/, int /*chunkZ*/,
                                                   WorldGenStatus status) {
    if (status == WorldGenStatus::Full) {
        ++generatedCount_;
    }
    const int percent = getProgressPercentage();
    const std::int64_t now = nowMs();
    if (now > nextMessageTimeMs_) {
        nextMessageTimeMs_ += 500;
        // Java logs TranslatableText("menu.preparingSpawn", clamp(pct,0,100)).
        const std::string msg =
            Texts::I18n::translate("menu.preparingSpawn",
                                                        {std::to_string(std::clamp(percent, 0, 100))});
        ::util::Logger::info("Server", msg);
    }
}

void WorldGenerationProgressLogger::stop() {
    ::util::Logger::info("Server", "Time elapsed: " +
        std::to_string(nowMs() - startTimeMs_) + " ms");
    nextMessageTimeMs_ = INT64_MAX;
}

int WorldGenerationProgressLogger::getProgressPercentage() const {
    if (totalCount_ <= 0) return 0;
    return static_cast<int>(generatedCount_ * 100LL / totalCount_);
}

} // namespace world
