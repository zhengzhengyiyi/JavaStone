#include "server/command/XpCommand.h"
#include "server/command/CommandArgs.h"

#include <cstdlib>
#include <sstream>

namespace server::command {

CommandResult XpCommand::execute(const CommandSource& source,
                                 const std::vector<std::string>& arguments) {
    // Java ExperienceCommand (/xp and /experience share the node):
    //   xp add <targets> <amount> [points|levels]
    //   xp set <targets> <amount> [points|levels]
    //   xp query <target> <points|levels>
    // targets is EntityArgumentType.players() (single player() for
    // query).
    if (arguments.empty() || !source.xpCommand) {
        return {false,
                "Usage: /xp add|set <targets> <amount> [points|levels]\n"
                "       /xp query <target> <points|levels>"};
    }
    const std::string& sub = arguments[0];
    if (sub != "add" && sub != "set" && sub != "query") {
        return {false,
                "Usage: /xp add|set <targets> <amount> [points|levels]\n"
                "       /xp query <target> <points|levels>"};
    }

    std::size_t index = 1;
    if (index >= arguments.size()) {
        return {false, "Usage: /xp " + sub + " <targets> ..."};
    }
    const std::string target = arguments[index++];

    // Resolve players() once for messaging and Java's not-found errors.
    std::vector<SelectorEntity> targets;
    std::string targetError;
    if (!resolvePlayerTargets(source, target, targets, targetError)) {
        return {false, targetError};
    }
    const std::string who = targets.size() == 1
        ? (targets.front().name.empty() ? "player" : targets.front().name)
        : std::to_string(targets.size()) + " players";

    if (sub == "query") {
        if (index >= arguments.size()) {
            return {false, "Usage: /xp query <target> <points|levels>"};
        }
        int unit;
        if (arguments[index] == "points" || arguments[index] == "point") {
            unit = 2;
        } else if (arguments[index] == "levels" ||
                   arguments[index] == "level" || arguments[index] == "l" ||
                   arguments[index] == "L") {
            unit = 3;
        } else {
            return {false, "Usage: /xp query <target> <points|levels>"};
        }
        ++index;
        if (index != arguments.size()) {
            return {false, "Usage: /xp query <target> <points|levels>"};
        }
        const int value = source.xpCommand(target, 0, unit, false);
        if (value < 0) return {false, "Experience query failed"};
        if (unit == 3) {
            return {true, who + " has " + std::to_string(value) +
                              " experience levels"};
        }
        return {true, who + " has " + std::to_string(value) +
                          " experience points"};
    }

    // add|set <targets> <amount> [points|levels]
    if (index >= arguments.size()) {
        return {false, "Usage: /xp " + sub + " <targets> <amount> [points|levels]"};
    }
    int amount;
    try {
        amount = std::stoi(arguments[index]);
    } catch (const std::exception&) {
        return {false, "Invalid amount: " + arguments[index]};
    }
    ++index;
    // Java: add takes any integer; set requires amount >= 0
    // (IntegerArgumentType.integer(0) rejects negatives at parse).
    if (sub == "set" && amount < 0) {
        return {false, "Amount must not be negative"};
    }

    int unit = 0; // points
    if (index < arguments.size()) {
        if (arguments[index] == "points" || arguments[index] == "point") {
            unit = 0;
        } else if (arguments[index] == "levels" ||
                   arguments[index] == "level" || arguments[index] == "l" ||
                   arguments[index] == "L") {
            unit = 1;
        } else {
            return {false, "Usage: /xp " + sub +
                              " <targets> <amount> [points|levels]"};
        }
        ++index;
    }
    if (index != arguments.size()) {
        return {false, "Usage: /xp " + sub +
                          " <targets> <amount> [points|levels]"};
    }

    const int result =
        source.xpCommand(target, amount, unit, sub == "set");
    if (result == -1) {
        return {false, "Invalid entity selector: " + target};
    }
    if (result == -2) {
        return {false, "Invalid experience amount"};
    }
    if (result <= 0) {
        return {false, "No player was found"};
    }
    const std::string verb = sub == "set" ? "Set" : "Given";
    const std::string unitName = unit == 1 ? "experience levels"
                                           : "experience points";
    if (targets.size() == 1) {
        return {true, verb + " " + std::to_string(amount) + " " +
                          unitName + " to " + who};
    }
    return {true, verb + " " + std::to_string(amount) + " " + unitName +
                      " to " + std::to_string(targets.size()) + " players"};
}

std::vector<std::string> XpCommand::suggest(const std::string& command, int /*cursorPos*/,
                                            const CommandSource& source) {
    const auto args = splitCommandArgs(command);
    std::vector<std::string> suggestions;
    const std::string base = args.empty() ? "/xp" : args[0];

    if (args.size() == 1) {
        suggestions.push_back(base + " add ");
        suggestions.push_back(base + " set ");
        suggestions.push_back(base + " query ");
    } else if (args.size() == 2 &&
               (args[1] == "add" || args[1] == "set" || args[1] == "query")) {
        for (const char* target : {"@s", "@p", "@a", "@r"}) {
            suggestions.push_back(base + " " + args[1] + " " +
                                  std::string(target) + " ");
        }
        if (!source.playerName.empty()) {
            suggestions.push_back(base + " " + args[1] + " " +
                                  source.playerName + " ");
        }
    } else if (args.size() == 3 &&
               (args[1] == "add" || args[1] == "set")) {
        suggestions.push_back(base + " " + args[1] + " " + args[2] +
                              " points");
        suggestions.push_back(base + " " + args[1] + " " + args[2] +
                              " levels");
    } else if (args.size() == 3 && args[1] == "query") {
        suggestions.push_back(base + " query " + args[2] + " points");
        suggestions.push_back(base + " query " + args[2] + " levels");
    }
    return suggestions;
}

} // namespace server::command
