#pragma once

#include "server/command/LocateCommand.h"
#include "server/command/TeleportCommand.h"
#include "server/command/GameruleCommand.h"
#include "server/command/GameModeCommand.h"
#include "server/command/GiveCommand.h"
#include "server/command/KillCommand.h"
#include "server/command/DifficultyCommand.h"

#include <string>
#include <vector>

using namespace std;

namespace server::command {

class CommandManager {
public:
    static std::vector<Command> commands;

    CommandResult execute(const std::string& commandLine, const CommandSource& source) const;

    static void init();
};

} // namespace server::command
