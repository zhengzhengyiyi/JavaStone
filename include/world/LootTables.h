#pragma once

#include "inventory/ItemStack.h"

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

// Java LootContext subset: the facts loot conditions/functions may
// inspect. Callers that know more (explosion power, the breaking tool,
// the killing player) should fill it in; defaults model an ordinary
// player break/kill.
struct LootContext {
    bool explosion = false;
    float explosionPower = 0.0f;
    // Singleplayer deaths are ~always player-caused, so this defaults
    // true; chest/block rolls simply never see killed_by_player tables.
    bool killedByPlayer = true;
    int lootingLevel = 0;
    // The tool used to break the block / kill the entity. Empty = bare
    // hands — match_tool enchant predicates then evaluate false, which
    // matches Java behaviour for unenchanted hands.
    inventory::ItemStack tool;
};

class LootTables {
public:
    // Points the loader at the assets root (same root ItemRegistry uses).
    static void initialize(const std::filesystem::path& assetRoot);
    // Roll a table like Java's LootTable.generate: returns item drops.
    // tableName is the path under loot_tables/ without extension,
    // e.g. "blocks/stone" or "entities/cow".
    static std::vector<LootDrop> roll(const std::string& tableName,
                                      const LootContext& ctx = {});
    // Deterministic variant: rolls with an mt19937 seeded from `seed`
    // (Java's per-container LootTableSeed). Used for worldgen chests so
    // contents are fixed per world+position, and by the speedrun seed
    // search to predict chest loot.
    static std::vector<LootDrop> rollSeeded(const std::string& tableName,
                                            std::int64_t seed,
                                            const LootContext& ctx = {});
    // Convenience: roll "blocks/<blockName>" for a block state name.
    static std::vector<LootDrop> rollForBlock(const std::string& blockName,
                                              const LootContext& ctx = {});
    static std::vector<LootDrop> rollForEntity(const std::string& entityName,
                                               const LootContext& ctx = {});
    // True when a JSON table exists (empty tables still count — they mean
    // "drops nothing", like Java's glass loot table).
    static bool hasTable(const std::string& tableName);
};

}
