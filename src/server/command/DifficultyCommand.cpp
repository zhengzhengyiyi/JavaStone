#include "server/command/DifficultyCommand.h"

#include <sstream>

namespace server::command {
namespace {

const std::vector<std::pair<std::string, int>>& difficulties() {
    // Java Difficulty ordinals: PEACEFUL=0, EASY=1, NORMAL=2, HARD=3.
    static const std::vector<std::pair<std::string, int>> modes = {
        {"peaceful", 0}, {"easy", 1}, {"normal", 2}, {"hard", 3}
    };
    return modes;
}

int difficultyId(const std::string& name) {
    for (const auto& [modeName, id] : difficulties()) {
        if (name == modeName) return id;
    }
    return -1;
}

std::string difficultyName(int id) {
    for (const auto& [name, modeId] : difficulties()) {
        if (modeId == id) return name;
    }
    return "normal";
}

} // namespace

CommandResult DifficultyCommand::execute(const CommandSource& source,
                                          const std::vector<std::string>& arguments) {
    if (arguments.empty()) {
        const int current = source.getDifficulty ? source.getDifficulty() : 2;
        return {true, "The difficulty is " + difficultyName(current)};
    }
    if (arguments.size() != 1) {
        return {false, "Usage: /difficulty <peaceful|easy|normal|hard>"};
    }
    const int id = difficultyId(arguments.front());
    if (id < 0) {
        return {false, "Unknown difficulty: " + arguments.front()};
    }
    if (source.setDifficulty) source.setDifficulty(id);
    // Java: "The difficulty has been set to <name>"
    return {true, "The difficulty has been set to " + difficultyName(id)};
}

std::vector<std::string> DifficultyCommand::suggest(const std::string& command, int /*cursorPos*/,
                                                    const CommandSource& /*source*/) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    if (args.size() == 1) {
        const std::string prefix = args[0];
        std::vector<std::string> suggestions;
        for (const auto& [name, id] : difficulties()) {
            suggestions.push_back(prefix + " " + name);
        }
        return suggestions;
    }
    return {};
}

} // namespace server::command
