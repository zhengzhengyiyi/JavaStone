#include "world/structure/TemplateFeature.h"

#include "world/ChunkSerializer.h"
#include "world/structure/StructureFeature.h"
#include "util/Random.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>

namespace world::structure {

const std::filesystem::path& TemplateFeature::basePath() {
    static const std::filesystem::path path = [] {
        // StructureManager uses "data/minecraft/structures" relative to the
        // working directory; allow override via env for tests/tools.
        if (const char* env = std::getenv("JAVASTONE_STRUCTURES"))
            return std::filesystem::path(env);
        return std::filesystem::path("data/minecraft/structures");
    }();
    return path;
}

const std::vector<std::filesystem::path>& TemplateFeature::listTemplates(const std::string& subdir) {
    static std::mutex mutex;
    // std::map (not unordered_map): callers hold references to the cached
    // vectors across later insertions, which must not invalidate them.
    static std::map<std::string, std::vector<std::filesystem::path>> cache;
    std::lock_guard<std::mutex> lock(mutex);
    auto it = cache.find(subdir);
    if (it != cache.end()) return it->second;

    std::vector<std::filesystem::path> out;
    const auto dir = basePath() / subdir;
    std::error_code ec;
    if (std::filesystem::is_directory(dir, ec)) {
        for (std::filesystem::directory_iterator it2(dir, ec), end;
             !ec && it2 != end; it2.increment(ec)) {
            if (it2->is_regular_file(ec) && it2->path().extension() == ".nbt")
                out.push_back(it2->path());
        }
    }
    std::sort(out.begin(), out.end());
    return cache.emplace(subdir, std::move(out)).first->second;
}

std::shared_ptr<StructureTemplate> TemplateFeature::loadTemplate(const std::string& relativePath) {
    return StructureTemplate::load(basePath() / relativePath);
}

void TemplateFeature::forEachStart(
        const StructureContext& context,
        int spacing, int separation, int seedModifier, int scanChunks,
        const std::function<bool(int worldX, int worldZ)>& biomeOk,
        const std::function<void(int startWorldX, int startWorldZ)>& fn,
        bool averagePairs) {
    constexpr int CHUNK = 16;
    const int firstChunkX = StructureFeature::floorDiv(context.originX, CHUNK) - scanChunks;
    const int firstChunkZ = StructureFeature::floorDiv(context.originZ, CHUNK) - scanChunks;
    const int lastChunkX =
        StructureFeature::floorDiv(context.originX + context.width - 1, CHUNK) + scanChunks;
    const int lastChunkZ =
        StructureFeature::floorDiv(context.originZ + context.depth - 1, CHUNK) + scanChunks;

    for (int chunkX = firstChunkX; chunkX <= lastChunkX; ++chunkX) {
        for (int chunkZ = firstChunkZ; chunkZ <= lastChunkZ; ++chunkZ) {
            const auto [startX, startZ] = StructureFeature::getSpacedStartChunk(
                context.worldSeed, chunkX, chunkZ, spacing, separation, seedModifier,
                averagePairs);
            if (chunkX != startX || chunkZ != startZ) continue;

            const int worldX = startX * CHUNK;
            const int worldZ = startZ * CHUNK;
            if (biomeOk && !biomeOk(worldX + 8, worldZ + 8)) continue;
            fn(worldX, worldZ);
        }
    }
}

::Random TemplateFeature::structureRandom(std::int64_t worldSeed,
                                        int startWorldX, int startWorldZ,
                                        std::int64_t salt) {
    const std::uint64_t mixed =
        static_cast<std::uint64_t>(worldSeed)
        ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(startWorldX)) * 0x9E3779B97F4A7C15ULL)
        ^ (static_cast<std::uint64_t>(static_cast<std::uint32_t>(startWorldZ)) * 0xC2B2AE3D27D4EB4FULL)
        ^ (static_cast<std::uint64_t>(salt) * 0x165667B19E3779F9ULL);
    return Random(static_cast<std::int64_t>(mixed));
}

int TemplateFeature::groundY(const StructureContext& context, int worldX, int worldZ) {
    (void)context;
    return world::ChunkSerializer::surfaceYAfterCavesSolid(context.worldSeed, worldX, worldZ);
}

void TemplateFeature::placeOnGround(StructureContext& context,
                                    const std::shared_ptr<StructureTemplate>& tpl,
                                    int worldX, int worldZ,
                                    int rotation, int paletteIndex,
                                    int surfaceOffset) {
    if (!tpl) return;
    const int gy = groundY(context, worldX, worldZ);
    if (gy < 0) return;
    tpl->place(context, worldX, gy + 1 + surfaceOffset, worldZ, rotation, paletteIndex);
}

} // namespace world::structure
