#pragma once

#include "server/command/LocateCommand.h"

#include <string>
#include <vector>

namespace server::command {

// World-space commands consolidated into one translation unit: world
// spawn, weather, default game mode, and chat-bridge commands
// (/tellraw, /title fall back to chat text — no title packets).
class SetWorldSpawnCommand {
public:
    static CommandResult execute(const CommandSource& source,
        const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
        int cursorPos, const CommandSource& source);
};

class WeatherCommand {
public:
    static CommandResult execute(const CommandSource& source,
        const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
        int cursorPos, const CommandSource& source);
};

class DefaultGameModeCommand {
public:
    static CommandResult execute(const CommandSource& source,
        const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
        int cursorPos, const CommandSource& source);
};

class TellRawCommand {
public:
    static CommandResult execute(const CommandSource& source,
        const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
        int cursorPos, const CommandSource& source);
};

class TitleCommand {
public:
    static CommandResult execute(const CommandSource& source,
        const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
        int cursorPos, const CommandSource& source);
};

}  // namespace server::command
