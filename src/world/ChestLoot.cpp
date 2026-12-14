#include "world/ChestLoot.h"

#include <map>
#include <tuple>

namespace world {

namespace {
using Key = std::tuple<int, int, int, int>;
std::map<Key, ChestLootEntry> g_tables;
std::mutex g_mutex;
// Thread-local capture buffer — see ChestLoot::startCapture.
thread_local std::vector<CapturedChest>* t_capture = nullptr;
} // namespace

std::int64_t ChestLoot::lootSeedFor(std::int64_t worldSeed,
                                    int x, int y, int z) {
    // splitmix64 over the world seed and packed position — same mixing
    // family TemplateFeature::structureRandom uses.
    std::uint64_t h = static_cast<std::uint64_t>(worldSeed);
    h ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) *
         0x9E3779B97F4A7C15ULL;
    h ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(y)) *
         0xC2B2AE3D27D4EB4FULL;
    h ^= static_cast<std::uint64_t>(static_cast<std::uint32_t>(z)) *
         0x165667B19E3779F9ULL;
    h ^= h >> 30;
    h *= 0xBF58476D1CE4E5B9ULL;
    h ^= h >> 27;
    h *= 0x94D049BB133111EBULL;
    h ^= h >> 31;
    return static_cast<std::int64_t>(h);
}

void ChestLoot::record(int dimension, int x, int y, int z,
                       const std::string& table, std::int64_t worldSeed) {
    if (table.empty()) return;
    ChestLootEntry entry{table, lootSeedFor(worldSeed, x, y, z)};
    if (t_capture)
        t_capture->push_back(
            CapturedChest{dimension, x, y, z, entry});
    std::lock_guard<std::mutex> lock(g_mutex);
    g_tables[{dimension, x, y, z}] = entry;
}

ChestLootEntry ChestLoot::lookup(int dimension, int x, int y, int z) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto it = g_tables.find({dimension, x, y, z});
    return it == g_tables.end() ? ChestLootEntry{} : it->second;
}

void ChestLoot::clear() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_tables.clear();
}

void ChestLoot::startCapture() {
    static thread_local std::vector<CapturedChest> buffer;
    buffer.clear();
    t_capture = &buffer;
}

std::vector<CapturedChest> ChestLoot::stopCapture() {
    if (!t_capture) return {};
    std::vector<CapturedChest> out;
    out.swap(*t_capture);
    t_capture = nullptr;
    return out;
}

} // namespace world
