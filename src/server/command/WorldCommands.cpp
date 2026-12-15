#include "server/command/WorldCommands.h"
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

} // namespace

CommandResult SetWorldSpawnCommand::execute(const CommandSource& source,
                                            const std::vector<std::string>& arguments) {
    if (arguments.empty() || !source.setSpawnPoint) {
        return {false, "Usage: /setworldspawn [<pos>]"};
    }
    // Java: no args -> executor's position; otherwise "<x> <y> <z>".
    double x = source.x, y = source.y, z = source.z;
    if (arguments.size() == 3) {
        try {
            x = parseCoordinateArg(arguments[0], source.x);
            y = parseCoordinateArg(arguments[1], source.y);
            z = parseCoordinateArg(arguments[2], source.z);
        } catch (...) {
            return {false, "Invalid position"};
        }
    } else if (!arguments.empty()) {
        return {false, "Usage: /setworldspawn [<x> <y> <z>]"};
    }
    source.setSpawnPoint(static_cast<int>(x), static_cast<int>(y),
                         static_cast<int>(z));
    return {true, "Set the world spawn point to " +
                      std::to_string(static_cast<int>(x)) + ", " +
                      std::to_string(static_cast<int>(y)) + ", " +
                      std::to_string(static_cast<int>(z))};
}

std::vector<std::string> SetWorldSpawnCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) return {"/setworldspawn"};
    return {};
}

CommandResult WeatherCommand::execute(const CommandSource& source,
                                      const std::vector<std::string>& arguments) {
    if (arguments.empty() || !source.setWeather) {
        return {false, "Usage: /weather clear|rain|thunder [duration]"};
    }
    const std::string& mode = arguments[0];
    if (mode != "clear" && mode != "rain" && mode != "thunder") {
        return {false, "Usage: /weather clear|rain|thunder [duration]"};
    }
    // Java: no duration -> 6000 ticks (5 min); duration is seconds in
    // [0, 1000000] -> ticks.
    std::int64_t durationTicks = 6000;
    if (arguments.size() >= 2) {
        int seconds;
        try {
            seconds = std::stoi(arguments[1]);
        } catch (...) {
            return {false, "Invalid duration: " + arguments[1]};
        }
        if (seconds < 0 || seconds > 1000000) {
            return {false, "Duration must be between 0 and 1000000"};
        }
        durationTicks = static_cast<std::int64_t>(seconds) * 20;
    }
    if (arguments.size() > 2) {
        return {false, "Usage: /weather clear|rain|thunder [duration]"};
    }
    const bool raining = mode != "clear";
    const bool thundering = mode == "thunder";
    source.setWeather(raining, thundering, durationTicks);
    if (mode == "clear") return {true, "Set weather to clear"};
    return {true, "Set weather to " + mode};
}

std::vector<std::string> WeatherCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) {
        return {"/weather clear", "/weather rain", "/weather thunder"};
    }
    return {};
}

CommandResult DefaultGameModeCommand::execute(
    const CommandSource& source, const std::vector<std::string>& arguments) {
    static const std::pair<const char*, int> kModes[] = {
        {"survival", 0}, {"creative", 1}, {"adventure", 2},
        {"spectator", 3}};
    if (arguments.empty() || !source.setDefaultGameMode) {
        return {false, "Usage: /defaultgamemode <survival|creative|adventure|spectator>"};
    }
    for (const auto& [name, id] : kModes) {
        if (arguments[0] == name) {
            source.setDefaultGameMode(id);
            return {true, "Default game mode set to " + arguments[0]};
        }
    }
    return {false, "Usage: /defaultgamemode <survival|creative|adventure|spectator>"};
}

std::vector<std::string> DefaultGameModeCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) {
        return {"/defaultgamemode survival", "/defaultgamemode creative",
                "/defaultgamemode adventure", "/defaultgamemode spectator"};
    }
    return {};
}

CommandResult TellRawCommand::execute(const CommandSource& source,
                                      const std::vector<std::string>& arguments) {
    // Java grammar: tellraw <targets> <message> — targets is
    // EntityArgumentType.players(), message is a greedy text component.
    if (arguments.size() < 2 || !source.tellRawPlayers) {
        return {false, "Usage: /tellraw <targets> <json>"};
    }
    const std::string target = arguments[0];
    std::vector<SelectorEntity> targets;
    std::string targetError;
    if (!resolvePlayerTargets(source, target, targets, targetError)) {
        return {false, targetError};
    }
    const std::string json = joinFrom(arguments, 1);
    const int sent = source.tellRawPlayers(target, json);
    if (sent < 0) {
        return {false, "Invalid entity selector: " + target};
    }
    if (sent == 0) {
        return {false, "No player was found"};
    }
    // Java TellRawCommand gives no feedback — empty message.
    return {true, ""};
}

std::vector<std::string> TellRawCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) return {"/tellraw @s "};
    return {};
}

CommandResult TitleCommand::execute(const CommandSource& source,
                                    const std::vector<std::string>& arguments) {
    // Java grammar: title <targets> <clear|reset|title <json>|
    // subtitle <json>|actionbar <json>|times <fadeIn> <stay> <fadeOut>>
    // — sends TitleS2CPacket to each players() match.
    if (arguments.size() < 2 || !source.titlePlayers) {
        return {false,
                "Usage: /title <targets> <title|actionbar|subtitle|times|clear|reset> [json] [fadeIn] [stay] [fadeOut]"};
    }
    const std::string target = arguments[0];
    const std::string& kind = arguments[1];
    std::vector<SelectorEntity> targets;
    std::string targetError;
    if (!resolvePlayerTargets(source, target, targets, targetError)) {
        return {false, targetError};
    }
    const std::string who = targets.size() == 1
        ? (targets.front().name.empty() ? "player" : targets.front().name)
        : std::to_string(targets.size()) + " players";

    // TitleS2CPacket.Action ordinals (Java): TITLE=0 SUBTITLE=1
    // ACTIONBAR=2 TIMES=3 CLEAR=4 RESET=5.
    if (kind == "clear" || kind == "reset") {
        const int action = kind == "clear" ? 4 : 5;
        const int sent = source.titlePlayers(target, action, "", -1, -1, -1);
        if (sent < 0) return {false, "Invalid entity selector: " + target};
        return {true, "Title " + kind + " for " + who};
    }
    int action;
    if (kind == "title") action = 0;
    else if (kind == "subtitle") action = 1;
    else if (kind == "actionbar") action = 2;
    else if (kind == "times") action = 3;
    else {
        return {false,
                "Usage: /title <targets> <title|actionbar|subtitle|times|clear|reset> [json] [fadeIn] [stay] [fadeOut]"};
    }

    if (action == 3) {
        // times <fadeIn> <stay> <fadeOut> — each an int >= 0 (Java
        // IntegerArgumentType.integer(0)).
        if (arguments.size() != 5) {
            return {false,
                    "Usage: /title <targets> times <fadeIn> <stay> <fadeOut>"};
        }
        int fade[3];
        for (int i = 0; i < 3; ++i) {
            try {
                fade[i] = std::stoi(arguments[2 + i]);
            } catch (const std::exception&) {
                return {false, "Invalid time: " + arguments[2 + i]};
            }
            if (fade[i] < 0) {
                return {false, "Time must be at least 0"};
            }
        }
        const int sent =
            source.titlePlayers(target, action, "", fade[0], fade[1], fade[2]);
        if (sent < 0) return {false, "Invalid entity selector: " + target};
        return {true, "Set title times for " + who};
    }

    if (arguments.size() < 3) {
        return {false, "Usage: /title <targets> " + kind + " <json>"};
    }
    const std::string json = joinFrom(arguments, 2);
    const int sent = source.titlePlayers(target, action, json, -1, -1, -1);
    if (sent < 0) return {false, "Invalid entity selector: " + target};
    std::string label = kind == "title" ? "title"
                      : kind == "subtitle" ? "subtitle" : "actionbar";
    return {true, "Shown " + label + " to " + who};
}

std::vector<std::string> TitleCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) return {"/title @s title "};
    if (args.size() == 2) {
        const std::string base = args[0] + " " + args[1];
        return {base + " title ", base + " actionbar ", base + " subtitle ",
                base + " times ", base + " clear", base + " reset"};
    }
    return {};
}

} // namespace server::command
