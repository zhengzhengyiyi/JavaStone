#include "server/command/GameModeCommand.h"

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

CommandResult GameModeCommand::execute(const CommandSource& /*source*/,
                                        const std::vector<std::string>& arguments) {
    if (arguments.size() != 1) {
        return {false, "Usage: /gamemode <survival|creative|adventure|spectator>"};
    }
    const int id = gameModeId(arguments.front());
    if (id < 0) {
        return {false, "Unknown game mode: " + arguments.front()};
    }
    return {true, "Set own game mode to " + arguments.front(), id};
}

std::vector<std::string> GameModeCommand::suggest(const std::string& command, int /*cursorPos*/,
                                                  const CommandSource& /*source*/) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    if (args.size() == 1) {
        const std::string prefix = args[0];
        std::vector<std::string> suggestions;
        for (const auto& [name, id] : gameModes()) {
            suggestions.push_back(prefix + " " + name);
        }
        return suggestions;
    }
    return {};
}

} // namespace server::command
