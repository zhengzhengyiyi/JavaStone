#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace world {

/**
 * LootTables mirrors Java's LootTableManager / Registries.LOOT_TABLE.
 * Tables are JSON files under <assetRoot>/minecraft/loot_tables/{blocks,entities}/
 * following the vanilla schema (pools -> rolls -> entries -> functions).
 */
struct LootDrop {
    int itemId = 0;
    int count = 1;
};

class LootTables {
public:
    // Points the loader at the assets root (same root ItemRegistry uses).
    static void initialize(const std::filesystem::path& assetRoot);
    // Roll a table like Java's LootTable.generate: returns item drops.
    // tableName is the path under loot_tables/ without extension,
    // e.g. "blocks/stone" or "entities/cow".
    static std::vector<LootDrop> roll(const std::string& tableName);
    // Convenience: roll "blocks/<blockName>" for a block state name.
    static std::vector<LootDrop> rollForBlock(const std::string& blockName);
    static std::vector<LootDrop> rollForEntity(const std::string& entityName);
    // True when a JSON table exists (empty tables still count — they mean
    // "drops nothing", like Java's glass loot table).
    static bool hasTable(const std::string& tableName);
};

}
