#include "server/command/CommandManager.h"

#include <sstream>
#include <vector>

namespace server::command {

CommandResult CommandManager::execute(const std::string& commandLine,
                                      const CommandSource& source) const {
    std::istringstream input(commandLine);
    std::string command;
    input >> command;
    if (!command.empty() && command.front() == '/') command.erase(command.begin());

    std::vector<std::string> arguments;
    std::string argument;
    while (input >> argument) arguments.push_back(std::move(argument));

    if (command == "locate") return LocateCommand::execute(source, arguments);
    return {false, "Unknown command: /" + command};
}

} // namespace server::command
