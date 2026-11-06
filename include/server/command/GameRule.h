#pragma once

#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

namespace server::command {

/**
 * World gamerule registry, mirroring Minecraft's GameRules. Rules are stored
 * as strings ("true"/"false" or an integer) and looked up by the commands and
 * gameplay systems that honor them. Values are session-scoped for now.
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

private:
    static std::unordered_map<std::string, std::pair<std::string, std::string>>& values();
};

} // namespace server::command
