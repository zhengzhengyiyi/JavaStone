#pragma once

#include "server/command/LocateCommand.h"

namespace server::command {

// Java EffectCommand (/effect give|clear), single-player targets.
class EffectCommand {
public:
    static CommandResult execute(const CommandSource& source,
                                 const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
                                            int cursorPos,
                                            const CommandSource& source);
};

} // namespace server::command
