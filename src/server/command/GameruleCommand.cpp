#include "server/command/GameruleCommand.h"
#include "server/command/GameRule.h"

#include <sstream>

namespace server::command {

CommandResult GameruleCommand::execute(const CommandSource& /*source*/,
                                        const std::vector<std::string>& arguments) {
    if (arguments.empty()) {
        std::ostringstream out;
        out << "Usage: /gamerule <rule> [value]. Rules:";
        for (const auto& [name, value, type] : GameRule::defaults()) {
            out << " " << name << " (" << GameRule::get(name) << ", " << type << ")";
        }
        return {true, out.str()};
    }
    const std::string& name = arguments.front();
    if (GameRule::get(name).empty()) {
        return {false, "Unknown gamerule: " + name};
    }
    if (arguments.size() == 1) {
        return {true, name + " = " + GameRule::get(name)};
    }
    if (arguments.size() > 2) {
        return {false, "Usage: /gamerule <rule> [value]"};
    }
    if (!GameRule::set(name, arguments[1])) {
        return {false, "Invalid value for " + name + ": " + arguments[1]};
    }
    return {true, "Gamerule " + name + " is now set to: " + GameRule::get(name)};
}

std::vector<std::string> GameruleCommand::suggest(const std::string& command, int /*cursorPos*/,
                                                  const CommandSource& /*source*/) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    std::vector<std::string> suggestions;
    const std::string prefix = args.empty() ? "/gamerule" : args[0];
    if (args.size() == 1) {
        for (const auto& [name, value, type] : GameRule::defaults()) {
            suggestions.push_back(prefix + " " + name);
        }
    } else if (args.size() == 2) {
        const std::string& rule = args[1];
        for (const auto& [name, value, type] : GameRule::defaults()) {
            if (name == rule) {
                if (type == "bool") {
                    suggestions.push_back(prefix + " " + name + " true");
                    suggestions.push_back(prefix + " " + name + " false");
                } else {
                    suggestions.push_back(prefix + " " + name + " 0");
                    suggestions.push_back(prefix + " " + name + " 1");
                    suggestions.push_back(prefix + " " + name + " 3");
                }
            }
        }
    }
    return suggestions;
}

} // namespace server::command
