#include "server/command/CommandManager.h"
#include "server/command/GameruleCommand.h"
#include "util/Logger.h"

#include <sstream>
#include <vector>
#include <iostream>

namespace server::command {

std::vector<std::pair<std::string, std::function<CommandResult(const CommandSource&, const std::vector<std::string>&)>>> server::command::CommandManager::commands;

void CommandManager::init() {
    commands.emplace_back("locate", [](const CommandSource& source, const std::vector<std::string>& arguments) {
        return LocateCommand::execute(source, arguments);
    });
    commands.emplace_back("tp", [](const CommandSource& source, const std::vector<std::string>& arguments) {
        return TeleportCommand::execute(source, arguments);
    });
    commands.emplace_back("teleport", [](const CommandSource& source, const std::vector<std::string>& arguments) {
        return TeleportCommand::execute(source, arguments);
    });
    commands.emplace_back("gamerule", [](const CommandSource& source, const std::vector<std::string>& arguments) {
        return GameruleCommand::execute(source, arguments);
    });
    commands.emplace_back("gamerules", [](const CommandSource& source, const std::vector<std::string>& arguments) {
        return GameruleCommand::execute(source, arguments);
    });
}

CommandResult CommandManager::execute(const std::string& commandLine,
                                      const CommandSource& source) const {
    std::istringstream input(commandLine);
    std::string command;
    input >> command;
    if (!command.empty() && command.front() == '/') command.erase(command.begin());

    std::vector<std::string> arguments;
    std::string argument;
    while (input >> argument) arguments.push_back(std::move(argument));

    for (const auto& _command : commands) {
        if (_command.first == command) {
            ::util::Logger::debug("Cmd", _command.first);
            return _command.second(source, arguments);
        }
    }

    // if (command == "locate") return LocateCommand::execute(source, arguments);
    // if (command == "tp" || command == "teleport") return TeleportCommand::execute(source, arguments);
    if (command == "gamemode") {
        if (arguments.size() != 1) {
            return {false, "Usage: /gamemode <survival|creative|adventure|spectator>"};
        }
        static const std::vector<std::pair<std::string, int>> gameModes = {
            {"survival", 0}, {"creative", 1}, {"adventure", 2}, {"spectator", 3}
        };
        for (const auto& [name, id] : gameModes) {
            if (arguments.front() == name) {
                return {true, "Set own game mode to " + name, id};
            }
        }
        return {false, "Unknown game mode: " + arguments.front()};
    }
    return {false, "Unknown command: /" + command};
}

} // namespace server::command
