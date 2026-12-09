#pragma once

#include "server/command/LocateCommand.h"

#include <string>
#include <vector>

namespace server::command {

// Mirrors net.minecraft.server.command.DamageCommand
// (/damage <target> <amount> [<damageType>] [at <location>] [by <entity>]
//  [from <cause>]). Singleplayer supports the target/amount form plus an
// optional ignored damage-type argument.
class DamageCommand {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command, int cursorPos,
                                            const CommandSource& source);
};

} // namespace server::command
