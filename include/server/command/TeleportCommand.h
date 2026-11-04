#pragma once

#include "server/command/LocateCommand.h"

#include <string>
#include <vector>

namespace server::command {

class TeleportCommand : public Command {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
};

} // namespace server::command
