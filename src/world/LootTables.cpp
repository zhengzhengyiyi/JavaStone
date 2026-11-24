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

void loadTableFile(const std::filesystem::path& path,
                   const std::string& key) {
    std::ifstream in(path);
    if (!in) return;
    std::ostringstream contents;
    contents << in.rdbuf();
    try {
        // First writer wins: assets/ tables (hand-tuned) take precedence
        // over the vanilla data/ dump for the same key.
        g_tables.emplace(key, Texts::JsonValue::parse(contents.str()));
    } catch (...) {
    }
}

void loadTables() {
    if (g_loaded) return;
    g_loaded = true;
    const auto root = (g_assetRoot.empty() ? std::filesystem::path("assets") : g_assetRoot);

    // Hand-authored overrides load FIRST: assets/minecraft/loot_tables/
    // {blocks,entities} are tuned for this engine's item ids and take
    // precedence over the vanilla data/ dump for the same key.
    const auto assetRoot = root / "minecraft" / "loot_tables";
    if (std::filesystem::is_directory(assetRoot)) {
        for (const auto& dir : {"blocks", "entities"}) {
            const auto tableDir = assetRoot / dir;
            if (!std::filesystem::is_directory(tableDir)) continue;
            for (const auto& entry : std::filesystem::directory_iterator(tableDir)) {
                if (entry.path().extension() != ".json") continue;
                loadTableFile(entry.path(),
                              std::string(dir) + "/" + entry.path().stem().string());
            }
        }
    }

    // Vanilla datapack tables: data/minecraft/loot_tables/** — sibling
    // of the assets root in the repo. Full recursive scan so chests/,
    // chests/village/, gameplay/ etc. load under their slash-separated
    // key ("chests/stronghold_library"). Only fills keys the assets
    // tables didn't already provide.
    for (const auto& dataBase : {root.parent_path() / "data" / "minecraft" / "loot_tables",
                                 root / "data" / "minecraft" / "loot_tables"}) {
    const auto dataRoot = dataBase;
    if (std::filesystem::is_directory(dataRoot)) {
        for (const auto& entry :
             std::filesystem::recursive_directory_iterator(dataRoot)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".json")
                continue;
            auto rel = std::filesystem::relative(entry.path(), dataRoot);
            rel.replace_extension();
            loadTableFile(entry.path(), rel.generic_string());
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

// Vanilla loot semantics: each pool roll picks ONE entry, weighted by
// "weight". Entries may nest via "alternatives" (weighted child pick)
// and "loot_table" references. set_count / set_count_uniform functions
// adjust the produced stack; namespaced types ("minecraft:item") and
// item names ("minecraft:iron_sword") are normalized.
std::string shortType(const std::string& type) {
    const auto colon = type.rfind(':');
    return colon == std::string::npos ? type : type.substr(colon + 1);
}

int itemIdForName(const std::string& name) {
    if (const auto* def = inventory::ItemRegistry::byIdentifier(name))
        return def->id;
    if (name.find(':') == std::string::npos) {
        if (const auto* def =
                inventory::ItemRegistry::byIdentifier("minecraft:" + name))
            return def->id;
    }
    return -1;
}

void rollEntry(const Texts::JsonValue& entry, std::vector<LootDrop>& out) {
    if (!entry.isObject() || !entry.contains("type") || !entry.at("type").isString())
        return;
    const std::string type = shortType(entry.at("type").asString());

    if (type == "alternatives" && entry.contains("children") &&
        entry.at("children").isArray()) {
        const auto& children = entry.at("children").asArray();
        double total = 0.0;
        for (const auto& child : children)
            total += child.isObject() && child.contains("weight") &&
                             child.at("weight").isNumber()
                         ? child.at("weight").asNumber()
                         : 1.0;
        if (total <= 0.0) return;
        double pick = std::uniform_real_distribution<double>(0.0, total)(g_rng);
        for (const auto& child : children) {
            pick -= child.isObject() && child.contains("weight") &&
                            child.at("weight").isNumber()
                        ? child.at("weight").asNumber()
                        : 1.0;
            if (pick <= 0.0) { rollEntry(child, out); return; }
        }
        if (!children.empty()) rollEntry(children.back(), out);
        return;
    }

    if ((type == "loot_table" || type == "tag") && entry.contains("name") &&
        entry.at("name").isString()) {
        std::string name = entry.at("name").asString();
        if (name.rfind("minecraft:", 0) == 0) name = name.substr(10);
        auto nested = LootTables::roll(name);
        out.insert(out.end(), nested.begin(), nested.end());
        return;
    }

    if (type != "item") return; // "empty" and unknown types produce nothing.
    if (!entry.contains("name") || !entry.at("name").isString()) return;
    const int itemId = itemIdForName(entry.at("name").asString());
    if (itemId < 0) return;
    const int maxCount = inventory::ItemRegistry::byId(itemId)
                             ? inventory::ItemRegistry::byId(itemId)->maxCount
                             : 64;

    int count = entry.contains("count") ? rollCount(entry.at("count"), 1) : 1;
    if (entry.contains("functions") && entry.at("functions").isArray()) {
        for (const auto& fn : entry.at("functions").asArray()) {
            if (!fn.isObject() || !fn.contains("function") ||
                !fn.at("function").isString())
                continue;
            const std::string ftype =
                shortType(fn.at("function").asString());
            if ((ftype == "set_count" || ftype == "set_count_uniform") &&
                fn.contains("count"))
                count = rollCount(fn.at("count"), count);
        }
    }
    count = std::clamp(count, 0, maxCount);
    if (count > 0) out.push_back({itemId, count});
}

void rollEntries(const Texts::JsonValue& pool, std::vector<LootDrop>& out) {
    if (!pool.contains("entries") || !pool.at("entries").isArray()) return;
    const auto& entries = pool.at("entries").asArray();

    double totalWeight = 0.0;
    for (const auto& entry : entries)
        totalWeight += entry.isObject() && entry.contains("weight") &&
                               entry.at("weight").isNumber()
                           ? entry.at("weight").asNumber()
                           : 1.0;

    for (int i = 0; i < rollCount(pool.contains("rolls") ? pool.at("rolls")
                                                        : Texts::JsonValue(1), 1);
         ++i) {
        if (totalWeight <= 0.0 || entries.empty()) break;
        double pick =
            std::uniform_real_distribution<double>(0.0, totalWeight)(g_rng);
        for (const auto& entry : entries) {
            pick -= entry.isObject() && entry.contains("weight") &&
                            entry.at("weight").isNumber()
                        ? entry.at("weight").asNumber()
                        : 1.0;
            if (pick <= 0.0) { rollEntry(entry, out); break; }
        }
    }
}

} // namespace

void LootTables::initialize(const std::filesystem::path& assetRoot) {
    g_assetRoot = assetRoot;
    loadTables();
}

std::vector<LootDrop> LootTables::roll(const std::string& tableName) {
    loadTables();
    // Table keys are stored un-namespaced ("chests/..."); NBT LootTable
    // strings carry the "minecraft:" prefix.
    const std::string key =
        tableName.rfind("minecraft:", 0) == 0 ? tableName.substr(10) : tableName;
    std::vector<LootDrop> drops;
    const auto it = g_tables.find(key);
    if (it == g_tables.end() || !it->second.isObject()) return drops;

    if (!it->second.contains("pools") || !it->second.at("pools").isArray()) return drops;
    for (const auto& pool : it->second.at("pools").asArray()) {
        if (!pool.isObject()) continue;
        rollEntries(pool, drops);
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
