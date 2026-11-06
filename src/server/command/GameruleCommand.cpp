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

} // namespace server::command
