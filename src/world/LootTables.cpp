#include "world/LootTables.h"

#include "inventory/ItemRegistry.h"
#include "util/text/JsonValue.h"

#include <fstream>
#include <random>
#include <sstream>
#include <unordered_map>

namespace world {
namespace {

std::filesystem::path g_assetRoot;
std::unordered_map<std::string, Texts::JsonValue> g_tables;
bool g_loaded = false;
std::mt19937 g_rng{std::random_device{}()};

void loadTables() {
    if (g_loaded) return;
    g_loaded = true;
    const auto root = (g_assetRoot.empty() ? std::filesystem::path("assets") : g_assetRoot) /
                      "minecraft" / "loot_tables";
    if (!std::filesystem::exists(root)) return;
    for (const auto& dir : {"blocks", "entities"}) {
        const auto tableDir = root / dir;
        if (!std::filesystem::is_directory(tableDir)) continue;
        for (const auto& entry : std::filesystem::directory_iterator(tableDir)) {
            if (entry.path().extension() != ".json") continue;
            std::ifstream in(entry.path());
            if (!in) continue;
            std::ostringstream contents;
            contents << in.rdbuf();
            try {
                g_tables[std::string(dir) + "/" + entry.path().stem().string()] =
                    Texts::JsonValue::parse(contents.str());
            } catch (...) {
            }
        }
    }
}

int rollCount(const Texts::JsonValue& countJson, int fallback) {
    if (countJson.isNumber()) return std::max(0, static_cast<int>(countJson.asNumber()));
    if (countJson.isObject()) {
        const int min = countJson.contains("min") ? static_cast<int>(countJson.at("min").asNumber()) : fallback;
        const int max = countJson.contains("max") ? static_cast<int>(countJson.at("max").asNumber()) : min;
        if (max <= min) return min;
        std::uniform_int_distribution<int> dist(min, max);
        return dist(g_rng);
    }
    return fallback;
}

void applyFunctions(const Texts::JsonValue& entry, int& count) {
    // Java LootItemFunction types we support: set_count, set_count uniform.
    if (!entry.contains("functions") || !entry.at("functions").isArray()) return;
    for (const auto& fn : entry.at("functions").asArray()) {
        if (!fn.isObject() || !fn.contains("function")) continue;
        const std::string& type = fn.at("function").asString();
        if (type == "set_count" && fn.contains("count")) {
            count = rollCount(fn.at("count"), count);
        } else if (type == "set_count_uniform" && fn.contains("count")) {
            count = rollCount(fn.at("count"), count);
        }
    }
}

void rollEntries(const Texts::JsonValue& pool, std::vector<LootDrop>& out) {
    if (!pool.contains("entries") || !pool.at("entries").isArray()) return;
    // Java LootPool: every entry is rolled independently; "weight" only
    // matters inside "alternatives" entries, which we don't author.
    for (const auto& entry : pool.at("entries").asArray()) {
        if (!entry.isObject() || !entry.contains("type") || !entry.at("type").isString() ||
            entry.at("type").asString() != "item" || !entry.contains("name")) continue;

        const std::string& name = entry.at("name").asString();
        const auto* def = inventory::ItemRegistry::byIdentifier(name);
        if (!def) continue;
        int count = entry.contains("count") ? rollCount(entry.at("count"), 1) : 1;
        applyFunctions(entry, count);
        count = std::clamp(count, 0, def->maxCount);
        if (count > 0) out.push_back({def->id, count});
    }
}

} // namespace

void LootTables::initialize(const std::filesystem::path& assetRoot) {
    g_assetRoot = assetRoot;
    loadTables();
}

std::vector<LootDrop> LootTables::roll(const std::string& tableName) {
    loadTables();
    std::vector<LootDrop> drops;
    const auto it = g_tables.find(tableName);
    if (it == g_tables.end() || !it->second.isObject()) return drops;

    if (!it->second.contains("pools") || !it->second.at("pools").isArray()) return drops;
    for (const auto& pool : it->second.at("pools").asArray()) {
        if (!pool.isObject()) continue;
        int rolls = 1;
        if (pool.contains("rolls")) rolls = rollCount(pool.at("rolls"), 1);
        for (int i = 0; i < rolls; ++i) rollEntries(pool, drops);
    }
    return drops;
}

std::vector<LootDrop> LootTables::rollForBlock(const std::string& blockName) {
    // blockName may be "minecraft:stone" or "stone".
    std::string shortName = blockName.substr(blockName.find(':') + 1);
    return roll("blocks/" + shortName);
}

std::vector<LootDrop> LootTables::rollForEntity(const std::string& entityName) {
    std::string shortName = entityName.substr(entityName.find(':') + 1);
    return roll("entities/" + shortName);
}

bool LootTables::hasTable(const std::string& tableName) {
    loadTables();
    return g_tables.find(tableName) != g_tables.end();
}

}
