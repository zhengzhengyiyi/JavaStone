#pragma once

#include <map>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace server::command {

/**
 * World gamerule registry, mirroring Minecraft's GameRules (1.16.1 rule
 * set). Rules are stored as strings ("true"/"false" or an integer) and
 * looked up by the commands and gameplay systems that honor them.
 *
 * Values are per-world in Java (LevelInfo.gameRules); the integrated
 * server hosts one world at a time so they live in a process-wide store.
 * WorldSaveHandler snapshots/restores them through level.dat's GameRules
 * compound via snapshotAll()/loadAll()/resetToDefaults().
 */
class GameRule {
public:
    // (name, default value, type) where type is "bool" or "int".
    static const std::vector<std::tuple<std::string, std::string, std::string>>& defaults();

    // Current value of a rule, or an empty string when unknown.
    static std::string get(const std::string& name);
    static bool getBool(const std::string& name, bool fallback = false);
    static int getInt(const std::string& name, int fallback = 0);

    // Validate and store a new value. Returns false for unknown rules or
    // values that do not match the rule's type.
    static bool set(const std::string& name, const std::string& value);

    // ---- level.dat GameRules persistence (Java GameRules.toNbt/load) ----

    // Every registered rule's current serialized value (Java writes ALL
    // rules to NBT, not just non-defaults).
    static std::map<std::string, std::string> snapshotAll();

    // Restore rules from a level.dat GameRules compound. Unknown names are
    // ignored like Java's DynamicLike lookup; invalid values keep the
    // current value.
    static void loadAll(const std::map<std::string, std::string>& values);

    // Reset every rule to its registered default (new world / world switch).
    static void resetToDefaults();

private:
    static std::unordered_map<std::string, std::pair<std::string, std::string>>& values();
};

} // namespace server::command
