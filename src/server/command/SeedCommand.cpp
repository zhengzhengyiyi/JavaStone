#include "server/command/SeedCommand.h"

namespace server::command {

CommandResult SeedCommand::execute(const CommandSource& source,
                                   const std::vector<std::string>& arguments) {
    if (!arguments.empty()) {
        return {false, "Usage: /seed"};
    }
    if (!source.getSeed) {
        return {false, "Seed is not available here."};
    }
    return {true, "Seed: [" + std::to_string(source.getSeed()) + "]"};
}

std::vector<std::string> SeedCommand::suggest(const std::string& /*command*/, int /*cursorPos*/,
                                              const CommandSource& /*source*/) {
    return {};
}

} // namespace server::command
