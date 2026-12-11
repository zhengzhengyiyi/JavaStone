#include "server/command/SpreadPlayersCommand.h"
#include "server/command/CommandArgs.h"

#include <string>

namespace server::command {

CommandResult SpreadPlayersCommand::execute(const CommandSource& source,
                                             const std::vector<std::string>& arguments) {
    if (!source.spreadPlayers) {
        return {false, "Spreadplayers requires a server source."};
    }
    // Two Java forms:
    //   <cx> <cz> <spreadDistance> <maxRange> <respectTeams> <targets>
    //   <cx> <cz> <spreadDistance> <maxRange> under <maxHeight>
    //       <respectTeams> <targets>
    if (arguments.size() != 6 && arguments.size() != 8) {
        return {false, "Usage: /spreadplayers <x> <z> <spreadDistance> "
                       "<maxRange> [under <maxHeight>] <respectTeams> <targets>"};
    }
    int maxHeight = 256; // Java's normal form passes 256
    std::size_t index = 4;
    if (arguments.size() == 8) {
        if (arguments[4] != "under") {
            return {false, "Expected 'under' before max height"};
        }
        try {
            maxHeight = std::stoi(arguments[5]);
        } catch (const std::exception&) {
            return {false, "Invalid max height: " + arguments[5]};
        }
        index = 6;
    }
    if (arguments[index] != "true" && arguments[index] != "false") {
        return {false, "Invalid boolean: " + arguments[index] +
                          " (expected true or false)"};
    }
    const bool respectTeams = arguments[index] == "true";
    const std::string& targets = arguments[index + 1];

    try {
        const double cx = parseCoordinateArg(arguments[0], source.x);
        const double cz = parseCoordinateArg(arguments[1], source.z);
        const float spreadDistance = std::stof(arguments[2]);
        const float maxRange = std::stof(arguments[3]);
        if (spreadDistance < 0.0f) {
            return {false, "Spread distance must be non-negative"};
        }
        if (maxRange < 1.0f) {
            return {false, "Max range must be at least 1"};
        }
        return source.spreadPlayers(cx, cz, spreadDistance, maxRange,
                                    maxHeight, respectTeams, targets);
    } catch (const std::exception&) {
        return {false, "Invalid arguments. Usage: /spreadplayers <x> <z> "
                       "<spreadDistance> <maxRange> [under <maxHeight>] "
                       "<respectTeams> <targets>"};
    }
}

std::vector<std::string> SpreadPlayersCommand::suggest(const std::string& command,
                                                       int /*cursorPos*/,
                                                       const CommandSource& source) {
    const auto args = splitCommandArgs(command);
    std::vector<std::string> suggestions;
    std::string head = args.empty() ? "/spreadplayers" : args[0];
    for (size_t i = 1; i < args.size(); ++i) head += " " + args[i];

    if (args.size() <= 4) {
        suggestions.push_back(head + " ~ ~ 1000 100 ");
    } else if (args.size() == 5) {
        // maxRange done: next is respectTeams or "under".
        const std::string prefix = head + " ";
        suggestions.push_back(prefix + "under ");
        suggestions.push_back(prefix + "true ");
        suggestions.push_back(prefix + "false ");
    } else if (args.size() == 6) {
        const std::string prefix = head + " ";
        if (args[5] == "under") {
            suggestions.push_back(prefix + "256 ");
        } else {
            suggestions.push_back(prefix + "@e");
            suggestions.push_back(prefix + "@a");
            suggestions.push_back(prefix + "@s");
        }
    } else if (args.size() == 7) {
        const std::string prefix = head + " ";
        if (args[5] == "under") {
            // maxHeight done: next is respectTeams.
            suggestions.push_back(prefix + "true ");
            suggestions.push_back(prefix + "false ");
        } else {
            suggestions.push_back(prefix + "@e");
            suggestions.push_back(prefix + "@a");
            suggestions.push_back(prefix + "@s");
        }
    } else {
        const std::string prefix = head + " ";
        suggestions.push_back(prefix + "@e");
        suggestions.push_back(prefix + "@a");
        suggestions.push_back(prefix + "@s");
    }
    (void)source;
    return suggestions;
}

} // namespace server::command
