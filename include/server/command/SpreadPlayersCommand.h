#pragma once

#include "server/command/LocateCommand.h"

#include <string>
#include <vector>

namespace server::command {

// Mirrors net.minecraft.server.command.SpreadPlayersCommand.
// Grammar: spreadplayers <cx> <cz> <spreadDistance> <maxRange>
//            <respectTeams> <targets>
//          spreadplayers <cx> <cz> <spreadDistance> <maxRange> under
//            <maxHeight> <respectTeams> <targets>
class SpreadPlayersCommand {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command, int cursorPos,
                                            const CommandSource& source);
};

} // namespace server::command
