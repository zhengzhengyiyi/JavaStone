#pragma once

#include "server/command/LocateCommand.h"

#include <string>
#include <vector>

namespace server::command {

class GameruleCommand : public Command {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
};

} // namespace server::command
