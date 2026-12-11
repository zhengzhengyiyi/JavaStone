#include "server/command/ServerCommands.h"
#include "server/command/CommandArgs.h"

#include <string>
#include <vector>

namespace server::command {
namespace {

std::string joinFrom(const std::vector<std::string>& args, std::size_t start) {
    std::string out;
    for (std::size_t i = start; i < args.size(); ++i) {
        if (i != start) out += ' ';
        out += args[i];
    }
    return out;
}

bool isSelfTarget(const CommandSource& source, const std::string& target) {
    return target == "@s" || target == "@p" || target == "@a" ||
           target == "@r" ||
           (!source.playerName.empty() && target == source.playerName);
}

int colorId(const std::string& name) {
    static const std::pair<const char*, int> k[] = {
        {"pink", 0}, {"blue", 1}, {"red", 2}, {"green", 3},
        {"yellow", 4}, {"purple", 5}, {"white", 6}};
    for (const auto& [n, id] : k) if (name == n) return id;
    return -1;
}

int styleId(const std::string& name) {
    static const std::pair<const char*, int> k[] = {
        {"progress", 0}, {"notched_6", 1}, {"notched_10", 2},
        {"notched_12", 3}, {"notched_20", 4}};
    for (const auto& [n, id] : k) if (name == n) return id;
    return -1;
}

} // namespace

CommandResult BossBarCommand::execute(const CommandSource& source,
                                      const std::vector<std::string>& arguments) {
    if (arguments.empty() || !source.sendBossBar) {
        return {false, "Usage: /bossbar add|remove|set|get|list ..."};
    }
    const std::string& sub = arguments[0];

    // /bossbar list — the server hook doesn't expose the registry to the
    // command layer, so list answers generically.
    if (sub == "list") {
        return {true, "Boss bars are tracked server-side"};
    }

    if (sub == "add") {
        // add <id> <name> [color] [style]
        if (arguments.size() < 3) {
            return {false, "Usage: /bossbar add <id> <name> [color] [style]"};
        }
        const std::string& id = arguments[1];
        const std::string name = joinFrom(arguments, 2);
        int color = 0, style = 0;
        if (arguments.size() == 5) {
            color = colorId(arguments[3]);
            style = styleId(arguments[4]);
            if (color < 0 || style < 0) {
                return {false, "Usage: /bossbar add <id> <name> [color] [style]"};
            }
        } else if (arguments.size() != 3) {
            return {false, "Usage: /bossbar add <id> <name> [color] [style]"};
        }
        source.sendBossBar(0 /*ADD*/, id, name, 1.0f, color, style);
        return {true, "Added boss bar " + id};
    }

    if (sub == "remove") {
        if (arguments.size() < 2) {
            return {false, "Usage: /bossbar remove <ids...>"};
        }
        for (std::size_t i = 1; i < arguments.size(); ++i) {
            source.sendBossBar(1 /*REMOVE*/, arguments[i], "", 0.0f, 0, 0);
        }
        return {true, "Removed boss bar(s)"};
    }

    if (sub == "set") {
        // set <id> (name <name>|color <color>|style <style>|value <0-100>)
        if (arguments.size() < 4) {
            return {false,
                    "Usage: /bossbar set <id> <name|color|style|value> <args>"};
        }
        const std::string& id = arguments[1];
        const std::string& prop = arguments[2];
        if (prop == "name") {
            source.sendBossBar(3 /*UPDATE_NAME*/, id,
                               joinFrom(arguments, 3), 0.0f, 0, 0);
        } else if (prop == "color") {
            const int c = colorId(arguments[3]);
            if (c < 0) return {false, "Unknown color: " + arguments[3]};
            source.sendBossBar(4 /*UPDATE_COLOR*/, id, "", 0.0f, c, 0);
        } else if (prop == "style") {
            const int s = styleId(arguments[3]);
            if (s < 0) return {false, "Unknown style: " + arguments[3]};
            source.sendBossBar(5 /*UPDATE_STYLE*/, id, "", 0.0f, 0, s);
        } else if (prop == "value") {
            float v;
            try {
                v = std::stof(arguments[3]) / 100.0f;
            } catch (...) {
                return {false, "Invalid value: " + arguments[3]};
            }
            if (v < 0.0f || v > 1.0f) {
                return {false, "Value must be between 0 and 100"};
            }
            source.sendBossBar(2 /*UPDATE_PROGRESS*/, id, "", v, 0, 0);
        } else {
            return {false,
                    "Usage: /bossbar set <id> <name|color|style|value> <args>"};
        }
        return {true, "Set boss bar " + id};
    }

    if (sub == "get") {
        if (arguments.size() != 2) {
            return {false, "Usage: /bossbar get <id>"};
        }
        return {true, "Boss bar " + arguments[1]};
    }

    return {false, "Usage: /bossbar add|remove|set|get|list ..."};
}

std::vector<std::string> BossBarCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) {
        return {"/bossbar add ", "/bossbar remove ", "/bossbar set ",
                "/bossbar get ", "/bossbar list"};
    }
    if (args.size() == 2 && args[0] == "/bossbar") {
        return {"/bossbar set name ", "/bossbar set color ",
                "/bossbar set style ", "/bossbar set value "};
    }
    return {};
}

CommandResult AdvancementCommand::execute(
    const CommandSource& source, const std::vector<std::string>& arguments) {
    if (arguments.size() < 2 || !source.advancementCommand) {
        return {false, "Usage: /advancement grant|revoke|test <id|*>"};
    }
    const std::string& action = arguments[0];
    const std::string id = joinFrom(arguments, 1);
    if (action != "grant" && action != "revoke" && action != "test") {
        return {false, "Usage: /advancement grant|revoke|test <id|*>"};
    }
    return source.advancementCommand(action, id);
}

std::vector<std::string> AdvancementCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) {
        return {"/advancement grant ", "/advancement revoke ",
                "/advancement test "};
    }
    return {};
}

CommandResult LootCommand::execute(const CommandSource& source,
                                   const std::vector<std::string>& arguments) {
    if (arguments.size() < 2 || !source.lootCommand) {
        return {false, "Usage: /loot spawn <pos> <loot_table> | give <player> <loot_table>"};
    }
    const std::string& mode = arguments[0];
    if (mode != "spawn" && mode != "give") {
        return {false, "Usage: /loot spawn <pos> <loot_table> | give <player> <loot_table>"};
    }
    if (mode == "give") {
        if (arguments.size() != 3 || !isSelfTarget(source, arguments[1])) {
            return {false, "No player was found"};
        }
        return source.lootCommand("give", arguments[2], source.x, source.y,
                                  source.z);
    }
    // spawn <x> <y> <z> <loot_table>
    if (arguments.size() != 5) {
        return {false, "Usage: /loot spawn <x> <y> <z> <loot_table>"};
    }
    double x, y, z;
    try {
        x = parseCoordinateArg(arguments[1], source.x);
        y = parseCoordinateArg(arguments[2], source.y);
        z = parseCoordinateArg(arguments[3], source.z);
    } catch (...) {
        return {false, "Invalid position"};
    }
    return source.lootCommand("spawn", arguments[4], x, y, z);
}

std::vector<std::string> LootCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) {
        return {"/loot spawn ", "/loot give "};
    }
    return {};
}

CommandResult RecipeCommand::execute(const CommandSource& source,
                                     const std::vector<std::string>& arguments) {
    if (arguments.size() < 2 || !source.recipeCommand) {
        return {false, "Usage: /recipe give|take <player> <recipe|*>"};
    }
    const std::string& action = arguments[0];
    if (action != "give" && action != "take") {
        return {false, "Usage: /recipe give|take <player> <recipe|*>"};
    }
    if (arguments.size() < 3) {
        return {false, "Usage: /recipe give|take <player> <recipe|*>"};
    }
    if (!isSelfTarget(source, arguments[1])) {
        return {false, "No player was found"};
    }
    std::vector<std::string> ids(arguments.begin() + 2, arguments.end());
    return source.recipeCommand(action, ids);
}

std::vector<std::string> RecipeCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) {
        return {"/recipe give @s ", "/recipe take @s "};
    }
    return {};
}

} // namespace server::command

namespace server::command {

CommandResult SaveAllCommand::execute(const CommandSource& source,
                                      const std::vector<std::string>& arguments) {
    if (arguments.size() > 1 ||
        (!arguments.empty() && arguments[0] != "flush")) {
        return {false, "Usage: /save-all [flush]"};
    }
    if (!source.saveAllWorld) {
        return {false, "Saving is not available here"};
    }
    return source.saveAllWorld();
}

std::vector<std::string> SaveAllCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) return {"/save-all", "/save-all flush"};
    return {};
}

CommandResult SaveOffCommand::execute(const CommandSource& source,
                                      const std::vector<std::string>& arguments) {
    if (!arguments.empty()) {
        return {false, "Usage: /save-off"};
    }
    if (!source.setAutosaveEnabled) {
        return {false, "Autosave control is not available here"};
    }
    source.setAutosaveEnabled(false);
    return {true, "Autosave disabled"};
}

std::vector<std::string> SaveOffCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) return {"/save-off"};
    return {};
}

CommandResult SaveOnCommand::execute(const CommandSource& source,
                                     const std::vector<std::string>& arguments) {
    if (!arguments.empty()) {
        return {false, "Usage: /save-on"};
    }
    if (!source.setAutosaveEnabled) {
        return {false, "Autosave control is not available here"};
    }
    source.setAutosaveEnabled(true);
    return {true, "Autosave enabled"};
}

std::vector<std::string> SaveOnCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) return {"/save-on"};
    return {};
}

CommandResult SetIdleTimeoutCommand::execute(
    const CommandSource& source, const std::vector<std::string>& arguments) {
    if (arguments.size() != 1) {
        return {false, "Usage: /setidletimeout <minutes>"};
    }
    int minutes;
    try {
        minutes = std::stoi(arguments[0]);
    } catch (...) {
        return {false, "Invalid idle timeout: " + arguments[0]};
    }
    if (minutes < 0) return {false, "Idle timeout cannot be negative"};
    if (!source.setIdleTimeout) {
        return {false, "Idle timeout is not available here"};
    }
    source.setIdleTimeout(minutes);
    return {true, "Idle timeout set to " + std::to_string(minutes) +
                      " minute(s)"};
}

std::vector<std::string> SetIdleTimeoutCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) return {"/setidletimeout "};
    return {};
}

} // namespace server::command
