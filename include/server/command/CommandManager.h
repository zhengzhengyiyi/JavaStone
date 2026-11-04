#pragma once

#include "server/command/LocateCommand.h"
#include "server/command/TeleportCommand.h"

#include <string>

using namespace std;

namespace server::command {

class CommandManager {
public:
    static vector<pair<string, std::function<CommandResult(const CommandSource&, const std::vector<std::string>&)>>> commands;

    CommandResult execute(const std::string& commandLine, const CommandSource& source) const;

    static void init();
};

} // namespace server::command
