#include "server/command/GameRule.h"

#include <cstdlib>

namespace server::command {

// Java GameRules.java RULE_TYPES registration order/values (1.16.1).
const std::vector<std::tuple<std::string, std::string, std::string>>& GameRule::defaults() {
    static const std::vector<std::tuple<std::string, std::string, std::string>> table = {
        {"doFireTick", "true", "bool"},
        {"mobGriefing", "true", "bool"},
        {"keepInventory", "false", "bool"},
        {"doMobSpawning", "true", "bool"},
        {"doMobLoot", "true", "bool"},
        {"doTileDrops", "true", "bool"},
        {"doEntityDrops", "true", "bool"},
        {"commandBlockOutput", "true", "bool"},
        {"naturalRegeneration", "true", "bool"},
        {"doDaylightCycle", "true", "bool"},
        {"logAdminCommands", "true", "bool"},
        {"showDeathMessages", "true", "bool"},
        {"randomTickSpeed", "3", "int"},
        {"sendCommandFeedback", "true", "bool"},
        {"reducedDebugInfo", "false", "bool"},
        {"spectatorsGenerateChunks", "true", "bool"},
        {"spawnRadius", "10", "int"},
        {"disableElytraMovementCheck", "false", "bool"},
        {"maxEntityCramming", "24", "int"},
        {"doWeatherCycle", "true", "bool"},
        {"doLimitedCrafting", "false", "bool"},
        {"maxCommandChainLength", "65536", "int"},
        {"announceAdvancements", "true", "bool"},
        {"disableRaids", "false", "bool"},
        {"doInsomnia", "true", "bool"},
        {"doImmediateRespawn", "false", "bool"},
        {"drowningDamage", "true", "bool"},
        {"fallDamage", "true", "bool"},
        {"fireDamage", "true", "bool"},
        {"doPatrolSpawning", "true", "bool"},
        {"doTraderSpawning", "true", "bool"},
        {"forgiveDeadPlayers", "true", "bool"},
        {"universalAnger", "false", "bool"},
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

std::map<std::string, std::string> GameRule::snapshotAll() {
    std::map<std::string, std::string> snapshot;
    for (const auto& [name, value, type] : defaults()) {
        snapshot[name] = get(name);
    }
    return snapshot;
}

void GameRule::loadAll(const std::map<std::string, std::string>& values_) {
    resetToDefaults();
    for (const auto& [name, value] : values_) {
        set(name, value);  // unknown names / bad values are ignored
    }
}

void GameRule::resetToDefaults() {
    auto& map = values();
    for (const auto& [name, value, type] : defaults()) {
        auto it = map.find(name);
        if (it != map.end()) it->second.first = value;
    }
}

} // namespace server::command
