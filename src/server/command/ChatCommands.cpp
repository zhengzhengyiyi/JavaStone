#include "server/command/ChatCommands.h"
#include "server/command/CommandArgs.h"
#include "server/command/CommandManager.h"

#include <sstream>

namespace server::command {

CommandResult MeCommand::execute(const CommandSource& source,
                                 const std::vector<std::string>& arguments) {
    if (arguments.empty()) {
        return {false, "Usage: /me <action>"};
    }
    std::string action;
    for (size_t i = 0; i < arguments.size(); ++i) {
        if (i) action += ' ';
        action += arguments[i];
    }
    const std::string name = source.playerName.empty() ? "Player" : source.playerName;
    return {true, "* " + name + " " + action};
}

std::vector<std::string> MeCommand::suggest(const std::string& /*command*/, int /*cursorPos*/,
                                            const CommandSource& /*source*/) {
    return {};
}

CommandResult SayCommand::execute(const CommandSource& /*source*/,
                                  const std::vector<std::string>& arguments) {
    if (arguments.empty()) {
        return {false, "Usage: /say <message>"};
    }
    std::string message;
    for (size_t i = 0; i < arguments.size(); ++i) {
        if (i) message += ' ';
        message += arguments[i];
    }
    return {true, message};
}

std::vector<std::string> SayCommand::suggest(const std::string& /*command*/, int /*cursorPos*/,
                                             const CommandSource& /*source*/) {
    return {};
}

CommandResult ListCommand::execute(const CommandSource& source,
                                   const std::vector<std::string>& /*arguments*/) {
    const std::string name = source.playerName.empty() ? "Player" : source.playerName;
    return {true, "There are 1 of a max of 20 players online: " + name};
}

std::vector<std::string> ListCommand::suggest(const std::string& /*command*/, int /*cursorPos*/,
                                              const CommandSource& /*source*/) {
    return {};
}

CommandResult HelpCommand::execute(const CommandSource& /*source*/,
                                   const std::vector<std::string>& /*arguments*/) {
    std::ostringstream out;
    out << "Available commands:\n";
    for (const auto& cmd : CommandManager::commands) {
        out << "/" << cmd.name;
        for (const auto& alias : cmd.aliases) out << "|/" << alias;
        out << " - " << cmd.description << "\n";
    }
    return {true, out.str()};
}

std::vector<std::string> HelpCommand::suggest(const std::string& /*command*/, int /*cursorPos*/,
                                              const CommandSource& /*source*/) {
    return {};
}

CommandResult MsgCommand::execute(const CommandSource& source,
                                  const std::vector<std::string>& arguments) {
    if (arguments.size() < 2) {
        return {false, "Usage: /msg <target> <message>"};
    }
    const std::string& target = arguments[0];
    const std::string self = source.playerName.empty() ? "Player" : source.playerName;
    // Singleplayer: the only reachable player is yourself.
    if (target != self && target != "@s") {
        return {false, "Player " + target + " not found"};
    }
    std::string message;
    for (size_t i = 1; i < arguments.size(); ++i) {
        if (i > 1) message += ' ';
        message += arguments[i];
    }
    return {true, self + " whispers to " + self + ": " + message};
}

std::vector<std::string> MsgCommand::suggest(const std::string& command, int /*cursorPos*/,
                                             const CommandSource& source) {
    const auto args = splitCommandArgs(command);
    std::vector<std::string> suggestions;
    if (args.size() == 1 && !source.playerName.empty()) {
        const std::string base = args[0];
        suggestions.push_back(base + " " + source.playerName);
    }
    return suggestions;
}

} // namespace server::command
