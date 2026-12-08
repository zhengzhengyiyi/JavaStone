#pragma once

#include "server/command/LocateCommand.h"

#include <string>
#include <vector>

namespace server::command {

// /me <action> — Java chat.type.emote: "* <name> <action>".
class MeCommand {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command, int cursorPos,
                                            const CommandSource& source);
};

// /say <message> — broadcasts the raw message text.
class SayCommand {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command, int cursorPos,
                                            const CommandSource& source);
};

// /list — Java "There are N of a max of M players online: names".
class ListCommand {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command, int cursorPos,
                                            const CommandSource& source);
};

// /help — lists every registered command with its description.
class HelpCommand {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command, int cursorPos,
                                            const CommandSource& source);
};

// /msg|tell|w <target> <message> — singleplayer whisper (only self exists).
class MsgCommand {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command, int cursorPos,
                                            const CommandSource& source);
};

} // namespace server::command
