#include "server/command/SpawnPointCommand.h"
#include "server/command/CommandArgs.h"

#include <cmath>
#include <sstream>

namespace server::command {

CommandResult SpawnPointCommand::execute(const CommandSource& source,
                                          const std::vector<std::string>& arguments) {
    if (!source.setSpawnPoint) {
        return {false, "Spawn point requires a server source."};
    }
    if (arguments.size() != 0 && arguments.size() != 3) {
        return {false, "Usage: /spawnpoint [<x> <y> <z>]"};
    }
    try {
        if (arguments.empty()) {
            source.setSpawnPoint(static_cast<int>(std::floor(source.x)),
                                 static_cast<int>(std::floor(source.y)),
                                 static_cast<int>(std::floor(source.z)));
        } else {
            const int x = static_cast<int>(parseCoordinateArg(arguments[0], source.x));
            const int y = static_cast<int>(parseCoordinateArg(arguments[1], source.y));
            const int z = static_cast<int>(parseCoordinateArg(arguments[2], source.z));
            source.setSpawnPoint(x, y, z);
        }
    } catch (const std::exception&) {
        return {false, "Invalid coordinates. Usage: /spawnpoint [<x> <y> <z>]"};
    }
    return {true, "Set the world spawn point"};
}

std::vector<std::string> SpawnPointCommand::suggest(const std::string& command, int /*cursorPos*/,
                                                    const CommandSource& source) {
    const auto args = splitCommandArgs(command);
    std::vector<std::string> suggestions;
    if (args.size() <= 3) {
        const std::string base = args.empty() ? "/spawnpoint" : args[0];
        std::ostringstream pos;
        pos << base << " ~ ~ ~";
        suggestions.push_back(pos.str());
        std::ostringstream absPos;
        absPos << base << " " << static_cast<int>(source.x) << " "
               << static_cast<int>(source.y) << " " << static_cast<int>(source.z);
        suggestions.push_back(absPos.str());
    }
    return suggestions;
}

} // namespace server::command
