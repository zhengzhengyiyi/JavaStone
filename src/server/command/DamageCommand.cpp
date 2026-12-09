#include "server/command/DamageCommand.h"
#include "server/command/CommandArgs.h"

#include <cstdlib>
#include <sstream>

namespace server::command {

CommandResult DamageCommand::execute(const CommandSource& source,
                                     const std::vector<std::string>& arguments) {
    // Java: /damage <target> <amount> [<damageType>] [at <location>]
    //       [by <entity>] [from <cause>]. Only target/amount/type are
    // meaningful here — location/entity/cause modifiers are accepted in
    // the grammar but have no effect in singleplayer.
    if (arguments.size() < 2) {
        return {false, "Usage: /damage <target> <amount> [<damageType>]"};
    }
    if (arguments.size() > 3) {
        return {false, "Usage: /damage <target> <amount> [<damageType>]"};
    }

    float amount;
    try { amount = std::stof(arguments[1]); }
    catch (...) { return {false, "Invalid amount: " + arguments[1]}; }
    if (amount == 0.0f) {
        return {false, "Amount must not be zero."};
    }

    const std::string& target = arguments[0];
    // Player selectors resolve to the executor (singleplayer has one
    // player) — same rule as /kill.
    const bool isSelf = target == "@s" || target == "me" ||
        (!source.playerName.empty() && target == source.playerName);
    const bool isPlayerSelector = isSelf || target == "@a" ||
        target == "@p" || target == "@r";
    if (isPlayerSelector) {
        if (!source.damagePlayer) {
            return {false, "Command not available"};
        }
        source.damagePlayer(amount);
        return {true, "Applied " + std::to_string(amount) + " damage"};
    }

    if (!source.damageEntities) {
        return {false, "Command not available"};
    }
    const int damaged = source.damageEntities(target, amount);
    if (damaged < 0) {
        return {false, "Unknown or unsupported target: " + target};
    }
    if (damaged == 0) {
        return {false, "No entity was found"};
    }
    return {true, "Applied " + std::to_string(amount) + " damage to " +
                      std::to_string(damaged) +
                      (damaged == 1 ? " entity" : " entities")};
}

std::vector<std::string> DamageCommand::suggest(const std::string& command,
                                                int /*cursorPos*/,
                                                const CommandSource& source) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    std::vector<std::string> suggestions;
    if (args.size() <= 1) {
        const std::string prefix = args.empty() ? "/damage" : args[0];
        if (std::string("/damage").rfind(prefix, 0) == 0 && prefix.size() <= 7)
            suggestions.push_back("/damage ");
        return suggestions;
    }
    if (args.size() == 2) {
        suggestions = {"@s", "@a", "@e", "@p", "@r"};
        if (!source.playerName.empty()) suggestions.push_back(source.playerName);
        return suggestions;
    }
    if (args.size() == 3) {
        suggestions = {"minecraft:generic", "minecraft:mob_attack",
                       "minecraft:player_attack", "minecraft:fall",
                       "minecraft:fire_tick", "minecraft:out_of_world"};
    }
    return suggestions;
}

} // namespace server::command
