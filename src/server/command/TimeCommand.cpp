#include "server/command/TimeCommand.h"
#include "server/command/CommandArgs.h"

#include <cstdint>
#include <sstream>

namespace server::command {
namespace {

// Java TimeCommand presets (ticks within the 24000-tick day).
std::int64_t presetTicks(const std::string& name) {
    if (name == "day") return 1000;
    if (name == "noon") return 6000;
    if (name == "night") return 13000;
    if (name == "midnight") return 18000;
    if (name == "sunrise") return 23000;
    if (name == "sunset") return 12000;
    return -1;
}

bool isPreset(const std::string& name) { return presetTicks(name) >= 0; }

} // namespace

CommandResult TimeCommand::execute(const CommandSource& source,
                                   const std::vector<std::string>& arguments) {
    if (!source.setTimeOfDay && !source.getTimeOfDay) {
        return {false, "Time command requires a server source."};
    }
    if (arguments.empty()) {
        return {false, "Usage: /time set <day|noon|night|midnight|sunrise|sunset|ticks> | add <ticks> | query <daytime|gametime>"};
    }

    const std::string& sub = arguments[0];
    if (sub == "set" && arguments.size() == 2) {
        std::int64_t ticks = presetTicks(arguments[1]);
        if (ticks < 0) {
            try { ticks = std::stoll(arguments[1]); }
            catch (...) { return {false, "Invalid time value: " + arguments[1]}; }
        }
        if (!source.setTimeOfDay) return {false, "Time is read-only here."};
        source.setTimeOfDay(ticks);
        return {true, "Set the time to " + std::to_string(ticks)};
    }
    if (sub == "add" && arguments.size() == 2) {
        std::int64_t delta;
        try { delta = std::stoll(arguments[1]); }
        catch (...) { return {false, "Invalid tick count: " + arguments[1]}; }
        if (!source.addTimeOfDay) return {false, "Time is read-only here."};
        source.addTimeOfDay(delta);
        return {true, "Added " + std::to_string(delta) + " to the time"};
    }
    if (sub == "query" && arguments.size() == 2) {
        const std::string& what = arguments[1];
        if (what == "daytime" && source.getTimeOfDay) {
            return {true, "The time is " + std::to_string(source.getTimeOfDay())};
        }
        if (what == "gametime" && source.getWorldAge) {
            return {true, "The time is " + std::to_string(source.getWorldAge())};
        }
        return {false, "Usage: /time query <daytime|gametime>"};
    }
    return {false, "Usage: /time set <value> | add <ticks> | query <daytime|gametime>"};
}

std::vector<std::string> TimeCommand::suggest(const std::string& command, int /*cursorPos*/,
                                              const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    std::vector<std::string> suggestions;
    const std::string base = args.empty() ? "/time" : args[0];

    if (args.size() == 1) {
        for (const char* sub : {"set", "add", "query"}) {
            suggestions.push_back(base + " " + sub);
        }
    } else if (args.size() == 2) {
        if (args[1] == "set") {
            for (const char* p : {"day", "noon", "night", "midnight", "sunrise", "sunset"}) {
                suggestions.push_back(base + " set " + p);
            }
        } else if (args[1] == "query") {
            suggestions.push_back(base + " query daytime");
            suggestions.push_back(base + " query gametime");
        }
    }
    return suggestions;
}

} // namespace server::command
