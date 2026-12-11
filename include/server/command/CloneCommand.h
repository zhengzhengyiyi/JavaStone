#pragma once

#include "server/command/LocateCommand.h"

#include <string>
#include <vector>

namespace server::command {

// Mirrors net.minecraft.server.command.CloneCommand.
// Grammar: clone <begin> <end> <destination>
//          [replace|masked|filtered <block>] [force|move|normal]
class CloneCommand {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command, int cursorPos,
                                            const CommandSource& source);
};

} // namespace server::command
