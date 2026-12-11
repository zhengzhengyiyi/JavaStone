#pragma once

#include "server/command/LocateCommand.h"

#include <string>
#include <vector>

namespace server::command {

// Server-state commands consolidated into one translation unit: boss
// bars (uuid registry + BossBarS2CPacket), advancements (PlayerAdvancements
// criterion grants), loot tables (LootTables::roll), and recipe-book
// unlock state.
class BossBarCommand {
public:
    static CommandResult execute(const CommandSource& source,
        const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
        int cursorPos, const CommandSource& source);
};

class AdvancementCommand {
public:
    static CommandResult execute(const CommandSource& source,
        const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
        int cursorPos, const CommandSource& source);
};

class LootCommand {
public:
    static CommandResult execute(const CommandSource& source,
        const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
        int cursorPos, const CommandSource& source);
};

class RecipeCommand {
public:
    static CommandResult execute(const CommandSource& source,
        const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
        int cursorPos, const CommandSource& source);
};

// Dedicated-server world commands consolidated here: /save-all,
// /save-off, /save-on, /setidletimeout.
class SaveAllCommand {
public:
    static CommandResult execute(const CommandSource& source,
        const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
        int cursorPos, const CommandSource& source);
};

class SaveOffCommand {
public:
    static CommandResult execute(const CommandSource& source,
        const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
        int cursorPos, const CommandSource& source);
};

class SaveOnCommand {
public:
    static CommandResult execute(const CommandSource& source,
        const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
        int cursorPos, const CommandSource& source);
};

class SetIdleTimeoutCommand {
public:
    static CommandResult execute(const CommandSource& source,
        const std::vector<std::string>& arguments);
    static std::vector<std::string> suggest(const std::string& command,
        int cursorPos, const CommandSource& source);
};

}  // namespace server::command
