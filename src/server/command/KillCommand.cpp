#include "server/command/KillCommand.h"

#include <sstream>
#include <string>

namespace server::command {

CommandResult KillCommand::execute(const CommandSource& source,
                                   const std::vector<std::string>& arguments) {
    // Java: /kill [<targets>] — no target means the command executor.
    if (arguments.size() > 1) {
        return {false, "Usage: /kill [<targets>]"};
    }
    if (arguments.empty()) {
        if (!source.killPlayer) {
            return {false, "Command not available"};
        }
        source.killPlayer();
        return {true, "Player was killed"};
    }

    const std::string& target = arguments[0];
    const bool isSelf = target == "@s" || target == "me" ||
        (!source.playerName.empty() && target == source.playerName);
    // Singleplayer has exactly one player, so every player selector
    // (@a/@p/@r) resolves to the executor.
    const bool isPlayerSelector = isSelf || target == "@a" || target == "@p" ||
        target == "@r";
    if (isPlayerSelector) {
        if (!source.killPlayer) {
            return {false, "Command not available"};
        }
        source.killPlayer();
        return {true, "Player was killed"};
    }

    if (!source.killEntities) {
        return {false, "Command not available"};
    }
    const int killed = source.killEntities(target);
    if (killed < 0) {
        return {false, "Unknown or unsupported target: " + target};
    }
    if (killed == 0) {
        return {false, "No entity was found"};
    }
    return {true, "Killed " + std::to_string(killed) +
                  (killed == 1 ? " entity" : " entities")};
}

std::vector<std::string> KillCommand::suggest(const std::string& command, int /*cursorPos*/,
                                              const CommandSource& source) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    std::vector<std::string> suggestions;
    if (args.size() <= 1) {
        const std::string prefix = args.empty() ? "/kill" : args[0];
        suggestions.push_back(prefix + " @s");
        suggestions.push_back(prefix + " @e");
        if (!source.playerName.empty()) {
            suggestions.push_back(prefix + " " + source.playerName);
        }
    }
    return suggestions;
}

} // namespace server::command
