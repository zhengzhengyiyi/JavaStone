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
    // Java BossBarCommand:
    //   add <id> <name:text>           (name is greedy — rest of line)
    //   remove <id>                    list
    //   set <id> name <text> | color <color> | style <style>
    //       | value <int>=0 | max <int>=1 | visible <bool>
    //       | players [<players()>]
    //   get <id> value|max|visible|players
    static const char* kUsage =
        "Usage: /bossbar add|remove|list|set|get ...";
    if (arguments.empty() || !source.bossBarCommand) {
        return {false, kUsage};
    }
    const std::string& sub = arguments[0];
    auto call = [&](int op, const std::string& id,
                    const std::string& text = "", int number = 0,
                    int color = 0, int style = 0, bool flag = false,
                    const std::string& players = "") {
        return source.bossBarCommand(op, id, text, number, color, style,
                                     flag, players);
    };

    if (sub == "list") {
        if (arguments.size() != 1) return {false, kUsage};
        return call(2, "");
    }
    if (sub == "add") {
        if (arguments.size() < 3) {
            return {false, "Usage: /bossbar add <id> <name>"};
        }
        // Java TextArgumentType.text() is greedy — the name is the rest
        // of the line (color/style are set via `set`, not `add`).
        return call(0, arguments[1], joinFrom(arguments, 2));
    }
    if (sub == "remove") {
        if (arguments.size() != 2) {
            return {false, "Usage: /bossbar remove <id>"};
        }
        return call(1, arguments[1]);
    }
    if (sub == "set") {
        if (arguments.size() < 4) {
            return {false,
                    "Usage: /bossbar set <id> <name|color|style|value|max|visible|players> <args>"};
        }
        const std::string& id = arguments[1];
        const std::string& prop = arguments[2];
        if (prop == "name") {
            return call(3, id, joinFrom(arguments, 3));
        }
        if (prop == "color") {
            if (arguments.size() != 4) {
                return {false, "Usage: /bossbar set <id> color <color>"};
            }
            const int c = colorId(arguments[3]);
            if (c < 0) return {false, "Unknown color: " + arguments[3]};
            return call(4, id, "", 0, c, 0);
        }
        if (prop == "style") {
            if (arguments.size() != 4) {
                return {false, "Usage: /bossbar set <id> style <style>"};
            }
            const int s = styleId(arguments[3]);
            if (s < 0) return {false, "Unknown style: " + arguments[3]};
            return call(5, id, "", 0, 0, s);
        }
        if (prop == "value" || prop == "max") {
            if (arguments.size() != 4) {
                return {false, "Usage: /bossbar set <id> " + prop + " <int>"};
            }
            int v;
            try {
                v = std::stoi(arguments[3]);
            } catch (...) {
                return {false, "Invalid " + prop + ": " + arguments[3]};
            }
            if (prop == "value" && v < 0) {
                return {false, "Value must not be negative"};
            }
            if (prop == "max" && v < 1) {
                return {false, "Max must be at least 1"};
            }
            return call(prop == "value" ? 6 : 7, id, "", v);
        }
        if (prop == "visible") {
            if (arguments.size() != 4) {
                return {false, "Usage: /bossbar set <id> visible <true|false>"};
            }
            const std::string& v = arguments[3];
            if (v != "true" && v != "false") {
                return {false, "Invalid visible value: " + v};
            }
            return call(8, id, "", 0, 0, 0, v == "true");
        }
        if (prop == "players") {
            // Java: bare `players` = empty set; `players <targets>` =
            // EntityArgumentType.players() (optional — empty match is
            // an empty set, not an error).
            if (arguments.size() == 3) {
                return call(9, id, "", 0, 0, 0, false, "");
            }
            const std::string selector = joinFrom(arguments, 3);
            if (!source.resolveSelector) {
                return {false, "Command not available"};
            }
            const SelectorResult result =
                source.resolveSelector(selector, true);
            if (!result.ok) {
                return {false, "Invalid entity selector: " + selector};
            }
            return call(9, id, "", 0, 0, 0, result.matched,
                        selector);
        }
        return {false,
                "Usage: /bossbar set <id> <name|color|style|value|max|visible|players> <args>"};
    }
    if (sub == "get") {
        if (arguments.size() != 3) {
            return {false, "Usage: /bossbar get <id> <value|max|visible|players>"};
        }
        static const std::pair<const char*, int> kProps[] = {
            {"value", 10}, {"max", 11}, {"visible", 12},
            {"players", 13}};
        for (const auto& [name, op] : kProps) {
            if (arguments[2] == name) {
                return call(op, arguments[1]);
            }
        }
        return {false,
                "Usage: /bossbar get <id> <value|max|visible|players>"};
    }
    return {false, kUsage};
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
    // Java AdvancementCommand:
    //   grant|revoke <targets:players()> everything
    //   grant|revoke <targets:players()> (only|from|until|through)
    //     <advancement> [criterion]   (criterion only valid with only)
    // `test` is kept as a non-Java debugging extension.
    static const char* kUsage =
        "Usage: /advancement grant|revoke <targets> "
        "(only|from|until|through) <advancement> [criterion] | everything\n"
        "       /advancement test <id>";
    if (arguments.empty() || !source.advancementCommand) {
        return {false, kUsage};
    }
    const std::string& action = arguments[0];
    if (action == "test") {
        if (arguments.size() < 2) return {false, kUsage};
        return source.advancementCommand("test", "",
                                         joinFrom(arguments, 1), "");
    }
    if (action != "grant" && action != "revoke") {
        return {false, kUsage};
    }
    if (arguments.size() < 3) return {false, kUsage};
    // Java: targets is EntityArgumentType.players() — full selector
    // grammar; always required even though singleplayer resolves to
    // the one player.
    const std::string& targets = arguments[1];
    std::vector<SelectorEntity> resolved;
    std::string targetError;
    if (!resolvePlayerTargets(source, targets, resolved, targetError)) {
        return {false, targetError};
    }
    const std::string& mode = arguments[2];
    if (mode == "everything") {
        if (arguments.size() != 3) return {false, kUsage};
        return source.advancementCommand(action, targets, "everything",
                                         "");
    }
    if (mode != "only" && mode != "from" && mode != "until" &&
        mode != "through") {
        return {false, kUsage};
    }
    if (arguments.size() < 4) {
        return {false, "Expected advancement id"};
    }
    const std::string advId = arguments[3];
    std::string criterion;
    if (arguments.size() > 4) {
        // Java: criterion is a greedyString argument only present under
        // `only` — any extra args under from/until/through are invalid.
        if (mode != "only") return {false, kUsage};
        criterion = joinFrom(arguments, 4);
    }
    return source.advancementCommand(action, targets,
                                     mode + " " + advId, criterion);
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
    // Java LootCommand: give <players()> <loot_table> |
    // spawn <pos> <loot_table>. The replace/fish/kill/mine/insert
    // subcommands are not implemented (loot contexts/block entity
    // inventories) — see PROCESS.md.
    static const char* kUsage =
        "Usage: /loot spawn <x> <y> <z> <loot_table> | "
        "give <players> <loot_table>";
    if (arguments.size() < 2 || !source.lootCommand) {
        return {false, kUsage};
    }
    const std::string& mode = arguments[0];
    if (mode == "give") {
        if (arguments.size() != 3) return {false, kUsage};
        // Java: players is EntityArgumentType.players() — full selector
        // grammar.
        std::vector<SelectorEntity> resolved;
        std::string targetError;
        if (!resolvePlayerTargets(source, arguments[1], resolved,
                                  targetError)) {
            return {false, targetError};
        }
        return source.lootCommand("give", arguments[1], arguments[2],
                                  source.x, source.y, source.z);
    }
    if (mode == "spawn") {
        if (arguments.size() != 5) return {false, kUsage};
        double x, y, z;
        try {
            x = parseCoordinateArg(arguments[1], source.x);
            y = parseCoordinateArg(arguments[2], source.y);
            z = parseCoordinateArg(arguments[3], source.z);
        } catch (...) {
            return {false, "Invalid position"};
        }
        return source.lootCommand("spawn", "", arguments[4], x, y, z);
    }
    return {false, kUsage};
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
    // Java RecipeCommand: give|take <targets:players()> <recipe|*>.
    if (arguments.size() < 3 || !source.recipeCommand) {
        return {false,
                "Usage: /recipe give|take <targets> <recipe|*>"};
    }
    const std::string& action = arguments[0];
    if (action != "give" && action != "take") {
        return {false,
                "Usage: /recipe give|take <targets> <recipe|*>"};
    }
    // Java: targets is EntityArgumentType.players() — full selector
    // grammar; recipe ids are the remaining arguments.
    const std::string& targets = arguments[1];
    std::vector<SelectorEntity> resolved;
    std::string targetError;
    if (!resolvePlayerTargets(source, targets, resolved, targetError)) {
        return {false, targetError};
    }
    std::vector<std::string> ids(arguments.begin() + 2, arguments.end());
    return source.recipeCommand(action, targets, ids);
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
