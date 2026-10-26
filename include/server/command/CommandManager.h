#pragma once

#include "server/command/LocateCommand.h"

#include <string>

namespace server::command {

class CommandManager {
public:
    CommandResult execute(const std::string& commandLine, const CommandSource& source) const;
};

} // namespace server::command
