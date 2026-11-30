#include "item/ToolData.h"

#include "util/text/JsonValue.h"

#include <algorithm>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <unordered_set>

namespace item {
namespace {

std::unordered_map<std::string, std::vector<std::string>> g_tagValues;
std::unordered_map<std::string, std::unordered_set<std::string>> g_expandedTags;
bool g_loaded = false;

std::string shortName(std::string_view name) {
    const std::size_t colon = name.rfind(':');
    return colon == std::string_view::npos ? std::string(name)
                                           : std::string(name.substr(colon + 1));
}

std::string blockName(std::string_view name) {
    if (name.find(':') == std::string_view::npos) return "minecraft:" + std::string(name);
    return std::string(name);
}

std::string tagName(std::string_view name) {
    if (!name.empty() && name.front() == '#') name.remove_prefix(1);
    return shortName(name);
}

void loadTagFile(const std::filesystem::path& path, const std::string& key) {
    std::ifstream in(path);
    if (!in) return;
    std::ostringstream contents;
    contents << in.rdbuf();
    try {
        const Texts::JsonValue json = Texts::JsonValue::parse(contents.str());
        if (!json.isObject() || !json.contains("values") ||
            !json.at("values").isArray())
            return;
        auto& values = g_tagValues[key];
        for (const auto& value : json.at("values").asArray()) {
            if (value.isString()) values.push_back(value.asString());
        }
    } catch (...) {
    }
}

void loadTags(const std::filesystem::path& dataRoot) {
    const auto dir = dataRoot / "tags" / "blocks";
    std::error_code error;
    if (!std::filesystem::is_directory(dir, error)) return;

    const auto tagsRoot = dataRoot / "tags";
    for (const auto& entry :
         std::filesystem::recursive_directory_iterator(dir, error)) {
        if (error || !entry.is_regular_file() || entry.path().extension() != ".json")
            continue;
        auto rel = std::filesystem::relative(entry.path(), tagsRoot);
        rel.replace_extension();
        loadTagFile(entry.path(), rel.generic_string()); // "blocks/<name>"
    }
}

void expandTag(const std::string& key, std::unordered_set<std::string>& out,
               std::unordered_set<std::string>& visiting) {
    const std::string tagKey = "blocks/" + tagName(key);
    if (!visiting.insert(tagKey).second) return;

    const auto it = g_tagValues.find(tagKey);
    if (it != g_tagValues.end()) {
        for (const std::string& value : it->second) {
            if (!value.empty() && value.front() == '#') {
                expandTag(tagName(value), out, visiting);
            } else {
                out.insert(blockName(value));
            }
        }
    }
    visiting.erase(tagKey);
}

const std::unordered_set<std::string>& expandedTag(const std::string& key) {
    if (const auto it = g_expandedTags.find(key); it != g_expandedTags.end())
        return it->second;

    std::unordered_set<std::string> out;
    std::unordered_set<std::string> visiting;
    expandTag(key, out, visiting);
    auto& cached = g_expandedTags[key];
    cached = std::move(out);
    return cached;
}

} // namespace

void ToolData::initialize(const std::filesystem::path& assetRoot) {
    reset();
    const auto root = assetRoot.empty() ? std::filesystem::path("assets") : assetRoot;
    // Same resolution as RecipeManager/LootTables: <assetRoot>/../data is the
    // repo layout, <assetRoot>/data is the layout copied next to the binary.
    for (const auto& dataBase : {
             root.parent_path() / "data" / "minecraft",
             root / "data" / "minecraft"}) {
        if (!std::filesystem::is_directory(dataBase)) continue;
        loadTags(dataBase);
    }
    g_loaded = true;
}

void ToolData::reset() {
    g_tagValues.clear();
    g_expandedTags.clear();
    g_loaded = false;
}

bool ToolData::matchesAnyTag(const std::string& blockName,
                             std::initializer_list<std::string_view> tags) {
    if (!g_loaded) return false;
    const std::string wanted = item::blockName(blockName);
    for (const std::string_view tag : tags) {
        const auto& members = expandedTag(std::string(tag.data(), tag.size()));
        if (members.find(wanted) != members.end()) return true;
    }
    return false;
}

} // namespace item
