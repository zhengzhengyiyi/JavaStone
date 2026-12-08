#include "world/RecipeManager.h"

#include "inventory/ItemRegistry.h"
#include "util/text/JsonValue.h"

#include <algorithm>
#include <fstream>
#include <functional>
#include <mutex>
#include <set>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace world {
namespace {

std::filesystem::path g_assetRoot;
bool g_loaded = false;

// An ingredient is a set of acceptable item ids (single item or expanded
// tag). Sorted for binary_search.
struct Ingredient {
    std::vector<int> itemIds;
};

struct Recipe {
    bool shaped = false;
    int width = 0;
    int height = 0;
    // Shaped: cells[y * width + x] indexes `keys`, -1 for a space cell.
    std::vector<int> cells;
    std::vector<Ingredient> keys;
    // Shapeless: one ingredient per required grid stack.
    std::vector<Ingredient> shapeless;
    int resultItem = 0;
    int resultCount = 1;
    // Java recipe registry id: "minecraft:" + path relative to recipes/.
    std::string id;
};

std::vector<Recipe> g_recipes;

// matchCrafting runs on the render thread (client craft prediction) and the
// network thread (IntegratedServer slot syncs) concurrently — the recipe
// book, match cache, and lazy-load flag all need one lock.
std::mutex g_mutex;

// matchCrafting is called on every crafting-grid slot sync (and twice per
// craft), and each call scans the whole recipe book. Grid states repeat
// constantly during normal play, so cache the match by grid contents —
// matching only depends on each slot's item id and emptiness.
std::unordered_map<std::uint64_t, CraftingMatch> g_matchCache;

std::uint64_t craftingGridKey(
    const std::array<inventory::ItemStack, 9>& grid) {
    std::uint64_t h = 1469598103934665603ull;
    for (const auto& slot : grid) {
        const std::uint64_t v =
            (static_cast<std::uint64_t>(static_cast<std::uint32_t>(slot.item)) << 1) |
            (slot.isEmpty() ? 0ull : 1ull);
        h ^= v;
        h *= 1099511628211ull;
    }
    return h;
}

// Cooking recipes (smelting/blasting/smoking/campfire_cooking), indexed by
// CookType ordinal. `result` is a plain item string in the 1.14 format.
struct CookingRecipe {
    Ingredient ingredient;
    int resultItem = 0;
    int cookTime = 200;
    float experience = 0.0f;
    std::string id;
};
std::array<std::vector<CookingRecipe>, 4> g_cooking;

// Raw tag values keyed "items/<name>" / "blocks/<name>"; entries are item
// names or "#tag" references (same kind) like the datapack format.
std::unordered_map<std::string, std::vector<std::string>> g_tagValues;
std::unordered_map<std::string, std::vector<int>> g_tagCache;

std::string shortType(const std::string& type) {
    const auto colon = type.rfind(':');
    return colon == std::string::npos ? type : type.substr(colon + 1);
}

std::string shortName(const std::string& name) {
    const auto colon = name.rfind(':');
    return colon == std::string::npos ? name : name.substr(colon + 1);
}

void loadJsonFile(const std::filesystem::path& path,
                  const std::function<void(const Texts::JsonValue&)>& fn) {
    std::ifstream in(path);
    if (!in) return;
    std::ostringstream contents;
    contents << in.rdbuf();
    try {
        fn(Texts::JsonValue::parse(contents.str()));
    } catch (...) {
    }
}

void loadTags(const std::filesystem::path& dataRoot) {
    for (const char* kind : {"items", "blocks"}) {
        const auto dir = dataRoot / "tags" / kind;
        if (!std::filesystem::is_directory(dir)) continue;
        for (const auto& entry :
             std::filesystem::recursive_directory_iterator(dir)) {
            if (!entry.is_regular_file() || entry.path().extension() != ".json")
                continue;
            auto rel = std::filesystem::relative(entry.path(), dataRoot / "tags");
            rel.replace_extension();
            const std::string key = rel.generic_string(); // "items/planks"
            loadJsonFile(entry.path(), [&](const Texts::JsonValue& json) {
                if (!json.isObject() || !json.contains("values") ||
                    !json.at("values").isArray())
                    return;
                auto& values = g_tagValues[key];
                for (const auto& v : json.at("values").asArray()) {
                    if (v.isString()) values.push_back(v.asString());
                }
            });
        }
    }
}

int itemIdForName(const std::string& name) {
    if (const auto* def = inventory::ItemRegistry::byIdentifier(name))
        return def->id;
    const std::string short_ = shortName(name);
    if (short_ != name) {
        if (const auto* def =
                inventory::ItemRegistry::byIdentifier("minecraft:" + short_))
            return def->id;
    }
    return -1;
}

// Expands a tag ("items/planks" or "blocks/planks") to item ids,
// following "#tag" references recursively.
void expandTag(const std::string& key, std::unordered_set<int>& out,
               std::unordered_set<std::string>& visiting) {
    if (!visiting.insert(key).second) return;
    const auto it = g_tagValues.find(key);
    if (it != g_tagValues.end()) {
        for (const std::string& value : it->second) {
            if (!value.empty() && value.front() == '#') {
                // Nested references stay in the same tag kind.
                expandTag(key.substr(0, key.find('/')) + "/" +
                              shortName(value.substr(1)),
                          out, visiting);
            } else {
                const int id = itemIdForName(value);
                if (id > 0) out.insert(id);
            }
        }
    }
    visiting.erase(key);
}

const std::vector<int>& expandTagCached(const std::string& key) {
    if (const auto it = g_tagCache.find(key); it != g_tagCache.end())
        return it->second;
    std::unordered_set<int> ids;
    std::unordered_set<std::string> visiting;
    expandTag(key, ids, visiting);
    auto& cached = g_tagCache[key];
    cached.assign(ids.begin(), ids.end());
    std::sort(cached.begin(), cached.end());
    return cached;
}

Ingredient parseIngredient(const Texts::JsonValue& json);

// A key/ingredient value is either one ingredient object or a list of
// alternative ingredient objects (e.g. torch's coal/charcoal "X" key).
void parseIngredientInto(const Texts::JsonValue& json, Ingredient& ing) {
    if (json.isArray()) {
        for (const auto& alt : json.asArray()) parseIngredientInto(alt, ing);
        return;
    }
    if (!json.isObject()) return;
    if (json.contains("item") && json.at("item").isString()) {
        const int id = itemIdForName(json.at("item").asString());
        if (id > 0) ing.itemIds.push_back(id);
    } else if (json.contains("tag") && json.at("tag").isString()) {
        const std::string tag = json.at("tag").asString();
        const std::string name = shortName(tag);
        // Item tags win; fall back to block tags (both exist for planks,
        // logs, wool, ... in the 1.14 datapack).
        for (const std::string& kind : {"items", "blocks"}) {
            const auto& ids = expandTagCached(kind + "/" + name);
            if (!ids.empty()) {
                ing.itemIds.insert(ing.itemIds.end(), ids.begin(), ids.end());
                break;
            }
        }
    }
}

Ingredient parseIngredient(const Texts::JsonValue& json) {
    Ingredient ing;
    parseIngredientInto(json, ing);
    std::sort(ing.itemIds.begin(), ing.itemIds.end());
    ing.itemIds.erase(std::unique(ing.itemIds.begin(), ing.itemIds.end()),
                      ing.itemIds.end());
    return ing;
}

bool parseResult(const Texts::JsonValue& json, Recipe& recipe) {
    if (!json.isObject() || !json.contains("result") ||
        !json.at("result").isObject())
        return false;
    const auto& result = json.at("result");
    if (!result.contains("item") || !result.at("item").isString()) return false;
    const int id = itemIdForName(result.at("item").asString());
    if (id <= 0) return false;
    recipe.resultItem = id;
    recipe.resultCount = result.contains("count") && result.at("count").isNumber()
                             ? std::max(1, static_cast<int>(result.at("count").asNumber()))
                             : 1;
    if (const auto* def = inventory::ItemRegistry::byId(id))
        recipe.resultCount = std::min(recipe.resultCount, def->maxCount);
    return true;
}

void parseShaped(const Texts::JsonValue& json, Recipe& recipe) {
    recipe.shaped = true;
    if (!json.contains("pattern") || !json.at("pattern").isArray() ||
        !json.contains("key") || !json.at("key").isObject())
        return;

    const auto& pattern = json.at("pattern").asArray();
    recipe.height = static_cast<int>(pattern.size());
    for (const auto& row : pattern) {
        if (row.isString())
            recipe.width = std::max(recipe.width, static_cast<int>(row.asString().size()));
    }
    if (recipe.width <= 0 || recipe.width > 3 || recipe.height > 3) return;

    // Map pattern characters to ingredient indices.
    std::unordered_map<char, int> keyIndex;
    int nextIndex = 0;
    for (const auto& [ch, value] : json.at("key").asObject()) {
        if (ch.empty()) continue;
        keyIndex[ch.front()] = nextIndex++;
        recipe.keys.push_back(parseIngredient(value));
    }

    recipe.cells.assign(recipe.width * recipe.height, -1);
    for (int y = 0; y < recipe.height; ++y) {
        if (!pattern[y].isString()) continue;
        const std::string& row = pattern[y].asString();
        for (int x = 0; x < recipe.width; ++x) {
            const char ch = x < static_cast<int>(row.size()) ? row[x] : ' ';
            if (ch == ' ') continue;
            const auto it = keyIndex.find(ch);
            if (it == keyIndex.end()) { recipe.cells.clear(); return; }
            recipe.cells[y * recipe.width + x] = it->second;
        }
    }
}

void parseShapeless(const Texts::JsonValue& json, Recipe& recipe) {
    recipe.shaped = false;
    if (!json.contains("ingredients") || !json.at("ingredients").isArray()) return;
    for (const auto& ing : json.at("ingredients").asArray())
        recipe.shapeless.push_back(parseIngredient(ing));
}

void loadRecipes(const std::filesystem::path& dataRoot) {
    const auto dir = dataRoot / "recipes";
    if (!std::filesystem::is_directory(dir)) return;

    std::vector<std::filesystem::path> files;
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(dir)) {
        if (entry.is_regular_file() && entry.path().extension() == ".json")
            files.push_back(entry.path());
    }
    std::sort(files.begin(), files.end());

    for (const auto& path : files) {
        // Java recipe id: "minecraft:" + path relative to recipes/.
        std::string recipeId = "minecraft:" +
            std::filesystem::relative(path, dir).generic_string();
        if (recipeId.size() > 5 && recipeId.compare(recipeId.size() - 5, 5, ".json") == 0)
            recipeId.resize(recipeId.size() - 5);
        loadJsonFile(path, [&](const Texts::JsonValue& json) {
            if (!json.isObject() || !json.contains("type") ||
                !json.at("type").isString())
                return;
            const std::string type = shortType(json.at("type").asString());
            // Cooking types: minecraft:{smelting,blasting,smoking,
            // campfire_cooking} — single ingredient, string result, optional
            // experience/cookingtime (defaults 0 / 200 like Java's recipe JSON).
            int cookIndex = -1;
            if (type == "smelting") cookIndex = 0;
            else if (type == "blasting") cookIndex = 1;
            else if (type == "smoking") cookIndex = 2;
            else if (type == "campfire_cooking") cookIndex = 3;
            if (cookIndex >= 0) {
                if (!json.contains("ingredient") ||
                    !json.contains("result") || !json.at("result").isString())
                    return;
                CookingRecipe cooking;
                cooking.ingredient = parseIngredient(json.at("ingredient"));
                if (cooking.ingredient.itemIds.empty()) return;
                cooking.resultItem = itemIdForName(json.at("result").asString());
                if (cooking.resultItem <= 0) return;
                if (json.contains("cookingtime") &&
                    json.at("cookingtime").isNumber())
                    cooking.cookTime = std::max(1, static_cast<int>(
                        json.at("cookingtime").asNumber()));
                if (json.contains("experience") &&
                    json.at("experience").isNumber())
                    cooking.experience = static_cast<float>(
                        json.at("experience").asNumber());
                cooking.id = recipeId;
                g_cooking[static_cast<std::size_t>(cookIndex)].push_back(
                    std::move(cooking));
                return;
            }
            Recipe recipe;
            recipe.id = recipeId;
            if (type == "crafting_shaped") parseShaped(json, recipe);
            else if (type == "crafting_shapeless") parseShapeless(json, recipe);
            else return; // stonecutting / special: other GUIs
            if (recipe.cells.empty() && recipe.shaped) return;
            if (!recipe.shaped && recipe.shapeless.empty()) return;
            if (!parseResult(json, recipe)) return;
            // Every ingredient must resolve to at least one item.
            const auto usable = [](const Ingredient& i) { return !i.itemIds.empty(); };
            if (recipe.shaped) {
                for (const int idx : recipe.cells)
                    if (idx >= 0 && !usable(recipe.keys[idx])) return;
            } else {
                for (const auto& i : recipe.shapeless)
                    if (!usable(i)) return;
            }
            g_recipes.push_back(std::move(recipe));
        });
    }
}

bool ingredientMatches(const Ingredient& ing, int itemId) {
    return std::binary_search(ing.itemIds.begin(), ing.itemIds.end(), itemId);
}

// Shapeless backtracking: assign each ingredient to a distinct grid slot.
bool matchShapeless(const Recipe& recipe,
                    const std::array<inventory::ItemStack, 9>& grid,
                    std::array<int, 9>& consume) {
    std::vector<int> slots;
    for (int i = 0; i < 9; ++i)
        if (!grid[i].isEmpty()) slots.push_back(i);
    if (slots.size() != recipe.shapeless.size()) return false;

    std::vector<int> assignment(recipe.shapeless.size(), -1);
    std::vector<bool> used(slots.size(), false);
    std::function<bool(int)> dfs = [&](int ingIdx) {
        if (ingIdx == static_cast<int>(recipe.shapeless.size())) return true;
        for (std::size_t s = 0; s < slots.size(); ++s) {
            if (used[s]) continue;
            if (!ingredientMatches(recipe.shapeless[ingIdx], grid[slots[s]].item))
                continue;
            used[s] = true;
            assignment[ingIdx] = slots[s];
            if (dfs(ingIdx + 1)) return true;
            used[s] = false;
            assignment[ingIdx] = -1;
        }
        return false;
    };
    if (!dfs(0)) return false;
    consume.fill(0);
    for (int slot : assignment)
        if (slot >= 0) consume[slot] = 1;
    return true;
}

CraftingMatch matchShaped(const Recipe& recipe,
                          const std::array<inventory::ItemStack, 9>& grid) {
    for (int dy = 0; dy <= 3 - recipe.height; ++dy) {
        for (int dx = 0; dx <= 3 - recipe.width; ++dx) {
            std::array<bool, 9> covered{};
            std::array<int, 9> consume{};
            bool ok = true;
            for (int y = 0; y < recipe.height && ok; ++y) {
                for (int x = 0; x < recipe.width && ok; ++x) {
                    const int gi = (dy + y) * 3 + (dx + x);
                    covered[gi] = true;
                    const int cell = recipe.cells[y * recipe.width + x];
                    if (cell < 0) {
                        if (!grid[gi].isEmpty()) ok = false;
                        continue;
                    }
                    if (grid[gi].isEmpty() ||
                        !ingredientMatches(recipe.keys[cell], grid[gi].item)) {
                        ok = false;
                        continue;
                    }
                    consume[gi] = 1;
                }
            }
            if (!ok) continue;
            // Cells outside the placed pattern must be empty.
            for (int i = 0; i < 9; ++i) {
                if (covered[i]) continue;
                if (!grid[i].isEmpty()) { ok = false; break; }
            }
            if (!ok) continue;
            CraftingMatch match;
            match.result = inventory::ItemStack(recipe.resultItem,
                                                recipe.resultCount);
            match.consume = consume;
            match.recipeId = recipe.id;
            match.valid = true;
            return match;
        }
    }
    return {};
}

// Parses the datapack recipes/tags exactly once. Java does this inside
// RecipeManager's JsonDataLoader.apply during reloadDataPacks (world load);
// RecipeManager::preload() triggers it at that same point, and the lazy
// fallback in matchCrafting covers any earlier caller.
void ensureLoaded() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_loaded) return;
    g_loaded = true;
    // Recipes live under <assetRoot>/../data/minecraft (repo layout) and
    // <assetRoot>/data/minecraft (copied next to the binary).
    const auto root =
        g_assetRoot.empty() ? std::filesystem::path("assets") : g_assetRoot;
    for (const auto& dataBase : {
             root.parent_path() / "data" / "minecraft",
             root / "data" / "minecraft"}) {
        if (!std::filesystem::is_directory(dataBase)) continue;
        loadTags(dataBase);
        loadRecipes(dataBase);
    }
}

} // namespace

void RecipeManager::initialize(const std::filesystem::path& assetRoot) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_assetRoot = assetRoot;
    g_loaded = false;
    g_recipes.clear();
    for (auto& list : g_cooking) list.clear();
    g_tagValues.clear();
    g_tagCache.clear();
    g_matchCache.clear();
}

void RecipeManager::preload() {
    ensureLoaded();
}

CraftingMatch RecipeManager::matchCrafting(
    const std::array<inventory::ItemStack, 9>& grid) {
    ensureLoaded();

    const std::uint64_t key = craftingGridKey(grid);
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (const auto it = g_matchCache.find(key); it != g_matchCache.end())
            return it->second;
    }

    CraftingMatch matched;
    for (const Recipe& recipe : g_recipes) {
        if (recipe.shaped) {
            matched = matchShaped(recipe, grid);
        } else {
            matched.valid = matchShapeless(recipe, grid, matched.consume);
            if (matched.valid) {
                matched.result = inventory::ItemStack(recipe.resultItem,
                                                      recipe.resultCount);
                matched.recipeId = recipe.id;
            }
        }
        if (matched.valid) break;
    }
    {
        std::lock_guard<std::mutex> lock(g_mutex);
        if (g_matchCache.size() >= 8192) g_matchCache.clear();
        g_matchCache.emplace(key, matched);
    }
    return matched;
}

CraftingMatch RecipeManager::matchCrafting2x2(
    const std::array<inventory::ItemStack, 4>& grid) {
    std::array<inventory::ItemStack, 9> padded{};
    for (int g = 0; g < 4; ++g)
        padded[(g / 2) * 3 + (g % 2)] = grid[static_cast<std::size_t>(g)];
    return matchCrafting(padded);
}

RecipeManager::CookingMatch RecipeManager::matchCooking(
    int itemId, CookType type) {
    ensureLoaded();
    const auto& recipes =
        g_cooking[static_cast<std::size_t>(type)];
    for (const CookingRecipe& recipe : recipes) {
        if (!ingredientMatches(recipe.ingredient, itemId)) continue;
        CookingMatch match;
        match.result = inventory::ItemStack(recipe.resultItem, 1);
        match.cookTime = recipe.cookTime;
        match.experience = recipe.experience;
        match.recipeId = recipe.id;
        match.valid = true;
        return match;
    }
    return {};
}

const std::vector<int>& RecipeManager::itemTagMembers(
    const std::string& tagName) {
    ensureLoaded();
    static const std::vector<int> empty;
    const std::string name = shortName(tagName);
    if (name.empty()) return empty;
    for (const std::string& kind : {"items", "blocks"}) {
        const auto& ids = expandTagCached(kind + "/" + name);
        if (!ids.empty()) return ids;
    }
    return empty;
}

} // namespace world
