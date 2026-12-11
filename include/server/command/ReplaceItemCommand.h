#pragma once

#include "server/command/LocateCommand.h"

#include <string>
#include <vector>

namespace server::command {

// Mirrors net.minecraft.server.command.ReplaceItemCommand.
// Grammar: replaceitem entity <targets> <slot> <item> [count]
//          replaceitem block <pos> <slot> <item> [count]
class ReplaceItemCommand {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command, int cursorPos,
                                            const CommandSource& source);
};

} // namespace server::command
