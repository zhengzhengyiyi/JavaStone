#include "server/command/GameModeCommand.h"
#include "server/command/CommandArgs.h"

#include <sstream>

namespace server::command {
namespace {

const std::vector<std::pair<std::string, int>>& gameModes() {
    static const std::vector<std::pair<std::string, int>> modes = {
        {"survival", 0}, {"creative", 1}, {"adventure", 2}, {"spectator", 3}
    };
    return modes;
}

int gameModeId(const std::string& name) {
    for (const auto& [modeName, id] : gameModes()) {
        if (name == modeName) return id;
    }
    return -1;
}

} // namespace

CommandResult GameModeCommand::execute(const CommandSource& source,
                                       const std::vector<std::string>& arguments) {
    // Java GameModeCommand: /gamemode <mode> [<target:players()>] —
    // the target defaults to the executor and accepts the full
    // players() selector grammar.
    if (arguments.empty() || arguments.size() > 2) {
        return {false,
                "Usage: /gamemode <survival|creative|adventure|spectator> [<target>]"};
    }
    const int id = gameModeId(arguments[0]);
    if (id < 0) {
        return {false, "Unknown game mode: " + arguments[0]};
    }
    if (arguments.size() == 2) {
        std::vector<SelectorEntity> targets;
        std::string targetError;
        if (!resolvePlayerTargets(source, arguments[1], targets,
                                  targetError)) {
            return {false, targetError};
        }
    }
    return {true, "Set game mode to " + arguments[0], id};
}

std::vector<std::string> GameModeCommand::suggest(const std::string& command, int /*cursorPos*/,
                                                  const CommandSource& source) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    std::vector<std::string> suggestions;
    const std::string prefix = args.empty() ? "/gamemode" : args[0];
    if (args.size() == 1) {
        for (const auto& [name, id] : gameModes()) {
            suggestions.push_back(prefix + " " + name);
        }
    } else if (args.size() == 2) {
        // Target position — entity selectors like Java's players().
        for (const char* target : {"@s", "@p", "@a", "@r"}) {
            suggestions.push_back(prefix + " " + args[1] + " " +
                                  std::string(target));
        }
        if (!source.playerName.empty()) {
            suggestions.push_back(prefix + " " + args[1] + " " +
                                  source.playerName);
        }
    }
    return suggestions;
}

} // namespace server::command
