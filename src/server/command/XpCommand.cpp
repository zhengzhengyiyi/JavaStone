#include "server/command/XpCommand.h"
#include "server/command/CommandArgs.h"

#include <cstdlib>
#include <sstream>

namespace server::command {

CommandResult XpCommand::execute(const CommandSource& source,
                                 const std::vector<std::string>& arguments) {
    if (!source.addExperiencePoints && !source.getExperienceLevel) {
        return {false, "Experience command requires a player source."};
    }
    if (arguments.empty()) {
        return {false, "Usage: /xp <amount> [points|levels] | /xp query"};
    }

    if (arguments[0] == "query") {
        if (!source.getExperienceLevel) {
            return {false, "Experience is not available here."};
        }
        return {true, "Your experience level is " +
                          std::to_string(source.getExperienceLevel())};
    }

    float amount;
    try { amount = std::stof(arguments[0]); }
    catch (...) { return {false, "Invalid amount: " + arguments[0]}; }
    if (amount == 0.0f) return {false, "Amount must not be zero."};

    const std::string unit = arguments.size() > 1 ? arguments[1] : "points";
    if (unit == "points" || unit == "point") {
        if (!source.addExperiencePoints) {
            return {false, "Experience is not available here."};
        }
        source.addExperiencePoints(amount);
        return {true, "Given " + std::to_string(static_cast<int>(amount)) +
                          " experience points"};
    }
    if (unit == "levels" || unit == "level" || unit == "l" || unit == "L") {
        if (!source.addExperienceLevels) {
            return {false, "Experience is not available here."};
        }
        source.addExperienceLevels(static_cast<int>(amount));
        return {true, "Given " + std::to_string(static_cast<int>(amount)) +
                          " experience levels"};
    }
    return {false, "Usage: /xp <amount> [points|levels] | /xp query"};
}

std::vector<std::string> XpCommand::suggest(const std::string& command, int /*cursorPos*/,
                                            const CommandSource& /*source*/) {
    const auto args = splitCommandArgs(command);
    std::vector<std::string> suggestions;
    const std::string base = args.empty() ? "/xp" : args[0];

    if (args.size() == 1) {
        suggestions.push_back(base + " query");
        suggestions.push_back(base + " 10 points");
        suggestions.push_back(base + " 10 levels");
    } else if (args.size() == 2 && args[1] != "query") {
        suggestions.push_back(base + " " + args[1] + " points");
        suggestions.push_back(base + " " + args[1] + " levels");
    }
    return suggestions;
}

} // namespace server::command
