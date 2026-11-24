#pragma once

#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace world {

/**
 * Records which loot table belongs to each generated chest so the server
 * can roll its contents lazily on first open. Keyed by (dimension, x, y, z).
 * Structure templates carry the table name in their block-entity NBT; the
 * hand-coded generators record their tables explicitly.
 */
class ChestLoot {
public:
    static void record(int dimension, int x, int y, int z,
                       const std::string& table);
    // Returns the recorded loot table ("chests/...") or empty string.
    static std::string lookup(int dimension, int x, int y, int z);
    static void clear();
};

} // namespace world
