#include "server/command/SetBlockCommand.h"
#include "server/command/BlockNames.h"
#include "server/command/CommandArgs.h"

#include <cmath>

namespace server::command {

CommandResult SetBlockCommand::execute(const CommandSource& source,
                                       const std::vector<std::string>& arguments) {
    if (!source.setBlockAt) {
        return {false, "Setblock requires a server source."};
    }
    if (arguments.size() != 4 && arguments.size() != 5) {
        return {false, "Usage: /setblock <x> <y> <z> <block> [destroy|keep|replace]"};
    }
    int mode = 0;
    if (arguments.size() == 5) {
        mode = parseFillMode(arguments[4]);
        if (mode < 0) {
            return {false, "Invalid mode: " + arguments[4] +
                              " (expected destroy, keep or replace)"};
        }
    }
    try {
        const int x = static_cast<int>(parseCoordinateArg(arguments[0], source.x));
        const int y = static_cast<int>(parseCoordinateArg(arguments[1], source.y));
        const int z = static_cast<int>(parseCoordinateArg(arguments[2], source.z));
        if (!source.setBlockAt(x, y, z, arguments[3], mode)) {
            return {false, "Could not set the block there"};
        }
    } catch (const std::exception&) {
        return {false, "Invalid coordinates or block. Usage: /setblock <x> <y> <z> <block> [mode]"};
    }
    return {true, "Block placed"};
}

std::vector<std::string> SetBlockCommand::suggest(const std::string& command, int /*cursorPos*/,
                                                  const CommandSource& source) {
    const auto args = splitCommandArgs(command);
    std::vector<std::string> suggestions;
    const std::string base = args.empty() ? "/setblock" : args[0];

    if (args.size() <= 3) {
        std::string pos = base;
        for (size_t i = 1; i < args.size(); ++i) pos += " " + args[i];
        suggestions.push_back(pos + " ~");
        suggestions.push_back(pos + " ~ ~ ~ minecraft:stone");
    } else if (args.size() == 4) {
        // x y z complete — next argument is the block name.
        const std::string head = base + " " + args[1] + " " + args[2] + " " + args[3] + " ";
        for (const auto& name : suggestBlockNames("minecraft:")) {
            suggestions.push_back(head + name);
            if (suggestions.size() >= 10) break;
        }
    } else if (args.size() == 5) {
        // args[4] is the block argument — it may carry "[props]".
        std::string namePrefix = args[4];
        const auto lb = namePrefix.find('[');
        std::string propsSuffix;
        if (lb != std::string::npos) {
            propsSuffix = namePrefix.substr(lb);
            namePrefix.resize(lb);
        }
        const std::string head = base + " " + args[1] + " " + args[2] + " " + args[3] + " ";
        for (const auto& name : suggestBlockNames(namePrefix)) {
            suggestions.push_back(head + name + propsSuffix);
            if (suggestions.size() >= 10) break;
        }
    } else if (args.size() == 6) {
        const std::string prefix = base + " " + args[1] + " " + args[2] + " " +
                                   args[3] + " " + args[4] + " ";
        for (const char* mode : {"destroy", "keep", "replace"}) {
            suggestions.push_back(prefix + mode);
        }
    }
    (void)source;
    return suggestions;
}

} // namespace server::command
