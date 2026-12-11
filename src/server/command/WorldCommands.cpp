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

// Minimal JSON text extraction for /tellraw — pulls the first "text"
// value out of a Java text-component literal. Falls back to the raw
// argument when it isn't JSON.
std::string jsonText(const std::string& raw) {
    const std::string key = "\"text\"";
    const std::size_t k = raw.find(key);
    if (k == std::string::npos) return raw;
    std::size_t i = raw.find(':', k + key.size());
    if (i == std::string::npos) return raw;
    i = raw.find('"', i + 1);
    if (i == std::string::npos) return raw;
    const std::size_t j = raw.find('"', i + 1);
    if (j == std::string::npos) return raw;
    return raw.substr(i + 1, j - i - 1);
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
    std::int64_t durationTicks = -1;  // -1 = until changed
    if (arguments.size() >= 2) {
        int seconds;
        try {
            seconds = std::stoi(arguments[1]);
        } catch (...) {
            return {false, "Invalid duration: " + arguments[1]};
        }
        if (seconds <= 0) return {false, "Duration must be positive"};
        durationTicks = static_cast<std::int64_t>(seconds) * 20;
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
    if (arguments.empty()) {
        return {false, "Usage: /tellraw <targets> <json>"};
    }
    // Java grammar: tellraw <targets> <message>. Singleplayer: only the
    // executing player exists, so the target token is validated loosely.
    const std::string& target = arguments[0];
    const bool isSelf = target == "@s" || target == "@p" || target == "@a" ||
                        target == "@r" ||
                        (!source.playerName.empty() && target == source.playerName);
    if (!isSelf) return {false, "No player was found"};
    if (arguments.size() < 2) {
        return {false, "Usage: /tellraw <targets> <json>"};
    }
    const std::string text = jsonText(joinFrom(arguments, 1));
    // Result.message is delivered as a system chat line — the closest
    // available channel without a dedicated raw-json packet.
    return {true, text};
}

std::vector<std::string> TellRawCommand::suggest(
    const std::string& command, int /*cursorPos*/, const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    if (args.size() <= 1) return {"/tellraw @s "};
    return {};
}

CommandResult TitleCommand::execute(const CommandSource& source,
                                    const std::vector<std::string>& arguments) {
    // Java: title <targets> <title|actionbar|subtitle|times|clear|reset>
    // <json> [fadeIn] [stay] [fadeOut]. Without title/actionbar S2C
    // packets the text is delivered through the chat channel instead.
    if (arguments.size() < 3) {
        return {false,
                "Usage: /title <targets> <title|actionbar|subtitle|times|clear|reset> [json] [fadeIn] [stay] [fadeOut]"};
    }
    const std::string& target = arguments[0];
    const bool isSelf = target == "@s" || target == "@p" || target == "@a" ||
                        target == "@r" ||
                        (!source.playerName.empty() && target == source.playerName);
    if (!isSelf) return {false, "No player was found"};
    const std::string& kind = arguments[1];
    if (kind == "clear" || kind == "reset") {
        return {true, "Title " + kind + " (displayed via chat in this build)"};
    }
    if (kind != "title" && kind != "actionbar" && kind != "subtitle") {
        return {false, "Usage: /title <targets> <title|actionbar|subtitle|times|clear|reset> [json] [fadeIn] [stay] [fadeOut]"};
    }
    const std::string text = jsonText(joinFrom(arguments, 2));
    return {true, text};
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
