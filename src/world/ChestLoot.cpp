#include "world/ChestLoot.h"

#include <map>
#include <tuple>

namespace world {

namespace {
using Key = std::tuple<int, int, int, int>;
std::map<Key, std::string> g_tables;
std::mutex g_mutex;
} // namespace

void ChestLoot::record(int dimension, int x, int y, int z,
                       const std::string& table) {
    if (table.empty()) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    g_tables[{dimension, x, y, z}] = table;
}

std::string ChestLoot::lookup(int dimension, int x, int y, int z) {
    std::lock_guard<std::mutex> lock(g_mutex);
    const auto it = g_tables.find({dimension, x, y, z});
    return it == g_tables.end() ? std::string() : it->second;
}

void ChestLoot::clear() {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_tables.clear();
}

} // namespace world
