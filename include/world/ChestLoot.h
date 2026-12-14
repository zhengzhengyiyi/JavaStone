#pragma once

#include <cstdint>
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
 *
 * Each entry also stores a deterministic loot seed derived from the world
 * seed and chest position — Java's RandomizableContainerBlockEntity
 * LootTableSeed analogue — so a given chest always rolls the same
 * contents in a given world (and seed searches can predict them).
 */
struct ChestLootEntry {
    std::string table;
    std::int64_t seed = 0;
};

// One chest record captured on the calling thread — used by the
// speedrun seed search to inspect loot tables without touching the
// process-global registry (safe under parallel volume generation).
struct CapturedChest {
    int dimension = 0;
    int x = 0, y = 0, z = 0;
    ChestLootEntry entry;
};

class ChestLoot {
public:
    static void record(int dimension, int x, int y, int z,
                       const std::string& table, std::int64_t worldSeed);
    // Returns the recorded entry (empty table = none).
    static ChestLootEntry lookup(int dimension, int x, int y, int z);
    // Deterministic per-(world, position) loot seed — splitmix64 over the
    // world seed and packed coordinates.
    static std::int64_t lootSeedFor(std::int64_t worldSeed,
                                    int x, int y, int z);
    static void clear();

    // Thread-local capture: while active, record() calls on THIS thread
    // are additionally appended to a private list. stopCapture() returns
    // them. Lets batch probes (seed search) read chest records without
    // racing the shared registry or needing it cleared.
    static void startCapture();
    static std::vector<CapturedChest> stopCapture();
};

} // namespace world
