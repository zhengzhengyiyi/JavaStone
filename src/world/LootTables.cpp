#include "world/LootTables.h"

#include "enchantment/Enchantment.h"
#include "inventory/ItemRegistry.h"
#include "util/text/JsonValue.h"
#include "world/RecipeManager.h"

#include <fstream>
#include <mutex>
#include <random>
#include <sstream>
#include <unordered_map>

namespace world {
namespace {

std::filesystem::path g_assetRoot;
std::unordered_map<std::string, Texts::JsonValue> g_tables;
bool g_loaded = false;
std::mt19937 g_rng{std::random_device{}()};
// rollSeeded() installs a per-call generator here so deterministic
// (world-seeded) chest rolls never touch the shared stream — and stay
// thread-safe against concurrent gameplay rolls.
thread_local std::mt19937* tLootRng = nullptr;
std::mt19937& lootRng() { return tLootRng ? *tLootRng : g_rng; }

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
    // call_once: parallel seed-search workers can reach rollSeeded()
    // simultaneously — the lazy load must not race on g_tables.
    static std::once_flag once;
    std::call_once(once, [] {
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
    });
}

int rollCount(const Texts::JsonValue& countJson, int fallback) {
    if (countJson.isNumber()) return std::max(0, static_cast<int>(countJson.asNumber()));
    if (countJson.isObject()) {
        const int min = countJson.contains("min") ? static_cast<int>(countJson.at("min").asNumber()) : fallback;
        const int max = countJson.contains("max") ? static_cast<int>(countJson.at("max").asNumber()) : min;
        if (max <= min) return min;
        std::uniform_int_distribution<int> dist(min, max);
        return dist(lootRng());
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

// Java LootCondition evaluation for the condition types the datapack
// actually uses. Conditions we cannot observe (block_state_property,
// entity_properties, location_check, damage_source_properties) evaluate
// false — matching "no silk touch / no special-state drops" survival
// behaviour; everything else falls through to false as well.
bool singleConditionPass(const Texts::JsonValue& cond,
                         const LootContext& ctx) {
    if (!cond.isObject() || !cond.contains("condition") ||
        !cond.at("condition").isString())
        return true;
    const std::string type = shortType(cond.at("condition").asString());
    if (type == "survives_explosion") return !ctx.explosion;
    if (type == "killed_by_player") return ctx.killedByPlayer;
    if (type == "random_chance") {
        const double p = cond.contains("chance") && cond.at("chance").isNumber()
                             ? cond.at("chance").asNumber()
                             : 0.0;
        return std::uniform_real_distribution<double>(0.0, 1.0)(lootRng()) < p;
    }
    if (type == "random_chance_with_looting") {
        const double p =
            (cond.contains("chance") && cond.at("chance").isNumber()
                 ? cond.at("chance").asNumber()
                 : 0.0) +
            ctx.lootingLevel * 0.01;
        return std::uniform_real_distribution<double>(0.0, 1.0)(lootRng()) < p;
    }
    if (type == "table_bonus") return ctx.lootingLevel > 0;
    if (type == "inverted") {
        // Java InvertedLootCondition wraps a single term.
        if (cond.contains("term"))
            return !singleConditionPass(cond.at("term"), ctx);
        return false;
    }
    if (type == "alternative" || type == "all_of") {
        if (!cond.contains("terms") || !cond.at("terms").isArray())
            return type == "all_of";
        if (type == "alternative") {
            for (const auto& term : cond.at("terms").asArray())
                if (singleConditionPass(term, ctx)) return true;
            return false;
        }
        for (const auto& term : cond.at("terms").asArray())
            if (!singleConditionPass(term, ctx)) return false;
        return true;
    }
    if (type == "match_tool") {
        // Java MatchToolLootCondition: item name + enchantments +
        // damage/count predicates. We check item and enchantments;
        // damage/count predicates are ignored (approximation).
        if (!cond.contains("predicate") || !cond.at("predicate").isObject())
            return true;
        const auto& pred = cond.at("predicate");
        if (pred.contains("item") && pred.at("item").isString()) {
            const int want = itemIdForName(pred.at("item").asString());
            if (want < 0 || ctx.tool.item != want) return false;
        }
        if (pred.contains("enchantments") &&
            pred.at("enchantments").isArray()) {
            for (const auto& ench : pred.at("enchantments").asArray()) {
                if (!ench.isObject() || !ench.contains("enchantment") ||
                    !ench.at("enchantment").isString())
                    continue;
                const int enchId = enchantment::idForName(
                    shortType(ench.at("enchantment").asString()));
                if (enchId < 0) return false;
                int minLevel = 1;
                if (ench.contains("levels") && ench.at("levels").isObject() &&
                    ench.at("levels").contains("min") &&
                    ench.at("levels").at("min").isNumber())
                    minLevel =
                        static_cast<int>(ench.at("levels").at("min").asNumber());
                if (enchantment::effectiveLevel(ctx.tool, enchId) < minLevel)
                    return false;
            }
        }
        return true;
    }
    // block_state_property / entity_properties / location_check /
    // damage_source_properties and anything unknown: false.
    return false;
}

bool conditionsPass(const Texts::JsonValue& holder,
                    const LootContext& ctx) {
    if (!holder.isObject() || !holder.contains("conditions") ||
        !holder.at("conditions").isArray())
        return true;
    for (const auto& cond : holder.at("conditions").asArray())
        if (!singleConditionPass(cond, ctx)) return false;
    return true;
}

// Java LootFunction application for the function types expressible as
// {itemId, count} drops. NBT/name/lore/enchant/contents functions are
// skipped — LootDrop cannot carry that data.
void applyFunctions(const Texts::JsonValue& holder,
                    int& count, const LootContext& ctx) {
    if (!holder.isObject() || !holder.contains("functions") ||
        !holder.at("functions").isArray())
        return;
    for (const auto& fn : holder.at("functions").asArray()) {
        if (!fn.isObject() || !fn.contains("function") ||
            !fn.at("function").isString())
            continue;
        const std::string ftype =
            shortType(fn.at("function").asString());
        if ((ftype == "set_count" || ftype == "set_count_uniform") &&
            fn.contains("count")) {
            count = rollCount(fn.at("count"), count);
        } else if (ftype == "limit_count" && fn.contains("limit") &&
                   fn.at("limit").isNumber()) {
            count = std::min(count,
                             static_cast<int>(fn.at("limit").asNumber()));
        } else if (ftype == "explosion_decay") {
            // Java ExplosionDecayLootFunction: gated by its own
            // condition (usually inverted survives_explosion) and scales
            // the count by the blast power.
            if (!fn.contains("condition") ||
                conditionsPass(fn, ctx)) {
                count = static_cast<int>(
                    count * std::max(0.0f, 1.0f - 0.5f * ctx.explosionPower));
            }
        } else if (ftype == "looting_enchant" || ftype == "apply_bonus") {
            // Java adds lootingLevel * random(0..2) per bonus level;
            // callers that already apply looting outside the table leave
            // ctx.lootingLevel at 0, so this is a no-op for them.
            if (ctx.lootingLevel > 0) {
                std::uniform_int_distribution<int> bonus(0, 2);
                count += ctx.lootingLevel * bonus(lootRng());
            }
        }
        // copy_name/copy_nbt/set_nbt/set_lore/set_name/set_contents/
        // set_stew_effect/set_damage/enchant_*/exploration_map/
        // furnace_smelt: need ItemStack fields LootDrop lacks.
    }
}

void rollEntry(const Texts::JsonValue& entry, std::vector<LootDrop>& out,
               const LootContext& ctx) {
    if (!entry.isObject() || !entry.contains("type") || !entry.at("type").isString())
        return;
    if (!conditionsPass(entry, ctx)) return;
    const std::string type = shortType(entry.at("type").asString());

    // Java GroupEntry: every child generates once.
    if (type == "group" && entry.contains("children") &&
        entry.at("children").isArray()) {
        for (const auto& child : entry.at("children").asArray())
            rollEntry(child, out, ctx);
        return;
    }
    // Java SequenceEntry: the first child that produces drops wins.
    if (type == "sequence" && entry.contains("children") &&
        entry.at("children").isArray()) {
        for (const auto& child : entry.at("children").asArray()) {
            const std::size_t before = out.size();
            rollEntry(child, out, ctx);
            if (out.size() != before) return;
        }
        return;
    }
    // Java DynamicEntry: contents/name/instrument depend on the loot
    // context (shulker contents, written-book title, note-block
    // instrument) — unrepresentable in {itemId,count} drops.
    if (type == "dynamic") return;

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
        double pick = std::uniform_real_distribution<double>(0.0, total)(lootRng());
        for (const auto& child : children) {
            pick -= child.isObject() && child.contains("weight") &&
                            child.at("weight").isNumber()
                        ? child.at("weight").asNumber()
                        : 1.0;
            if (pick <= 0.0) { rollEntry(child, out, ctx); return; }
        }
        if (!children.empty()) rollEntry(children.back(), out, ctx);
        return;
    }

    if (type == "loot_table" && entry.contains("name") &&
        entry.at("name").isString()) {
        std::string name = entry.at("name").asString();
        if (name.rfind("minecraft:", 0) == 0) name = name.substr(10);
        auto nested = LootTables::roll(name, ctx);
        out.insert(out.end(), nested.begin(), nested.end());
        return;
    }

    // Java TagEntry: expands an item tag into one entry per member
    // (e.g. creeper -> music_discs). Falls back to a same-named loot
    // table when the tag has no members.
    if (type == "tag" && entry.contains("name") &&
        entry.at("name").isString()) {
        std::string name = entry.at("name").asString();
        const auto& members = RecipeManager::itemTagMembers(name);
        if (!members.empty()) {
            int count = entry.contains("count")
                            ? rollCount(entry.at("count"), 1)
                            : 1;
            applyFunctions(entry, count, ctx);
            for (const int memberId : members) {
                const int maxCount =
                    inventory::ItemRegistry::byId(memberId)
                        ? inventory::ItemRegistry::byId(memberId)->maxCount
                        : 64;
                const int clamped = std::clamp(count, 0, maxCount);
                if (clamped > 0) out.push_back({memberId, clamped});
            }
            return;
        }
        if (name.rfind("minecraft:", 0) == 0) name = name.substr(10);
        auto nested = LootTables::roll(name, ctx);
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
    applyFunctions(entry, count, ctx);
    count = std::clamp(count, 0, maxCount);
    if (count > 0) out.push_back({itemId, count});
}

void rollEntries(const Texts::JsonValue& pool, std::vector<LootDrop>& out,
                 const LootContext& ctx) {
    if (!pool.contains("entries") || !pool.at("entries").isArray()) return;
    if (!conditionsPass(pool, ctx)) return;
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
            std::uniform_real_distribution<double>(0.0, totalWeight)(lootRng());
        for (const auto& entry : entries) {
            pick -= entry.isObject() && entry.contains("weight") &&
                            entry.at("weight").isNumber()
                        ? entry.at("weight").asNumber()
                        : 1.0;
            if (pick <= 0.0) { rollEntry(entry, out, ctx); break; }
        }
    }
}

} // namespace

void LootTables::initialize(const std::filesystem::path& assetRoot) {
    g_assetRoot = assetRoot;
    loadTables();
}

std::vector<LootDrop> LootTables::roll(const std::string& tableName,
                                    const LootContext& ctx) {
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
        rollEntries(pool, drops, ctx);
    }
    return drops;
}

std::vector<LootDrop> LootTables::rollSeeded(const std::string& tableName,
                                             std::int64_t seed,
                                             const LootContext& ctx) {
    // Fold the 64-bit loot seed into mt19937's 32-bit state via
    // splitmix64 — same mixer ChestLoot::lootSeedFor uses.
    std::uint64_t z = static_cast<std::uint64_t>(seed);
    z ^= z >> 30;
    z *= 0xBF58476D1CE4E5B9ULL;
    z ^= z >> 27;
    z *= 0x94D049BB133111EBULL;
    z ^= z >> 31;
    std::mt19937 local(static_cast<std::uint32_t>(z));
    tLootRng = &local;
    std::vector<LootDrop> drops = roll(tableName, ctx);
    tLootRng = nullptr;
    return drops;
}

std::vector<LootDrop> LootTables::rollForBlock(
    const std::string& blockName, const LootContext& ctx) {
    // blockName may be "minecraft:stone" or "stone".
    std::string shortName = blockName.substr(blockName.find(':') + 1);
    return roll("blocks/" + shortName, ctx);
}

std::vector<LootDrop> LootTables::rollForEntity(
    const std::string& entityName, const LootContext& ctx) {
    std::string shortName = entityName.substr(entityName.find(':') + 1);
    return roll("entities/" + shortName, ctx);
}

bool LootTables::hasTable(const std::string& tableName) {
    loadTables();
    return g_tables.find(tableName) != g_tables.end();
}

}
