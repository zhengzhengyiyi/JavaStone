#include "world/StructureEntitySpawns.h"

#include <mutex>
#include <set>
#include <tuple>

namespace world {

namespace {
std::vector<PendingEntitySpawn> g_pending;
// Dedup set kept in sync with g_pending; cleared entries are simply
// re-insertable (a re-generated chunk may legitimately re-record).
std::set<std::tuple<int, int, int, int, std::string>> g_seen;
std::mutex g_mutex;
} // namespace

void recordStructureEntitySpawn(const PendingEntitySpawn& spawn) {
    if (spawn.type.empty()) return;
    const auto key = std::make_tuple(
        spawn.dimension, static_cast<int>(spawn.x),
        static_cast<int>(spawn.y), static_cast<int>(spawn.z),
        spawn.type);
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_seen.insert(key).second) return;
    g_pending.push_back(spawn);
}

std::vector<PendingEntitySpawn> drainStructureEntitySpawns() {
    std::lock_guard<std::mutex> lock(g_mutex);
    std::vector<PendingEntitySpawn> out;
    out.swap(g_pending);
    // g_seen intentionally survives the drain: the end-city piece graph
    // re-runs for every chunk the structure overlaps, on worker threads
    // spread across many ticks — clearing here would let a later chunk
    // re-record an already-spawned marker and duplicate the entity.
    return out;
}

void clearStructureEntitySpawns() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pending.clear();
    g_seen.clear();
}

} // namespace world
