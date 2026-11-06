#include "server/command/GameRule.h"

#include <cstdlib>

namespace server::command {

const std::vector<std::tuple<std::string, std::string, std::string>>& GameRule::defaults() {
    static const std::vector<std::tuple<std::string, std::string, std::string>> table = {
        {"doMobSpawning", "true", "bool"},
        {"mobGriefing", "true", "bool"},
        {"doDaylightCycle", "true", "bool"},
        {"doFireTick", "true", "bool"},
        {"keepInventory", "false", "bool"},
        {"sendCommandFeedback", "true", "bool"},
        {"randomTickSpeed", "3", "int"},
    };
    return table;
}

std::unordered_map<std::string, std::pair<std::string, std::string>>& GameRule::values() {
    static std::unordered_map<std::string, std::pair<std::string, std::string>> store = [] {
        std::unordered_map<std::string, std::pair<std::string, std::string>> map;
        for (const auto& [name, value, type] : defaults()) {
            map.emplace(name, std::make_pair(value, type));
        }
        return map;
    }();
    return store;
}

std::string GameRule::get(const std::string& name) {
    const auto& map = values();
    const auto it = map.find(name);
    return it == map.end() ? std::string() : it->second.first;
}

bool GameRule::getBool(const std::string& name, bool fallback) {
    const std::string value = get(name);
    if (value.empty()) return fallback;
    return value == "true";
}

int GameRule::getInt(const std::string& name, int fallback) {
    const std::string value = get(name);
    if (value.empty()) return fallback;
    return std::atoi(value.c_str());
}

bool GameRule::set(const std::string& name, const std::string& value) {
    auto& map = values();
    const auto it = map.find(name);
    if (it == map.end()) return false;
    const std::string& type = it->second.second;
    if (type == "bool") {
        if (value != "true" && value != "false") return false;
    } else {
        char* end = nullptr;
        std::strtol(value.c_str(), &end, 10);
        if (end == value.c_str() || *end != '\0') return false;
    }
    it->second.first = value;
    return true;
}

} // namespace server::command
