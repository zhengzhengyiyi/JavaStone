#include "server/command/FillCommand.h"
#include "server/command/BlockNames.h"
#include "server/command/CommandArgs.h"

namespace server::command {

CommandResult FillCommand::execute(const CommandSource& source,
                                   const std::vector<std::string>& arguments) {
    if (!source.fillBlocks) {
        return {false, "Fill requires a server source."};
    }
    if (arguments.size() != 7 && arguments.size() != 8) {
        return {false, "Usage: /fill <x1> <y1> <z1> <x2> <y2> <z2> <block> [destroy|keep|replace]"};
    }
    int mode = 0;
    if (arguments.size() == 8) {
        mode = parseFillMode(arguments[7]);
        if (mode < 0) {
            return {false, "Invalid mode: " + arguments[7] +
                              " (expected destroy, keep or replace)"};
        }
    }
    try {
        const int x1 = static_cast<int>(parseCoordinateArg(arguments[0], source.x));
        const int y1 = static_cast<int>(parseCoordinateArg(arguments[1], source.y));
        const int z1 = static_cast<int>(parseCoordinateArg(arguments[2], source.z));
        const int x2 = static_cast<int>(parseCoordinateArg(arguments[3], source.x));
        const int y2 = static_cast<int>(parseCoordinateArg(arguments[4], source.y));
        const int z2 = static_cast<int>(parseCoordinateArg(arguments[5], source.z));
        const int changed = source.fillBlocks(x1, y1, z1, x2, y2, z2, arguments[6], mode);
        if (changed < 0) {
            return {false, "Could not fill the region"};
        }
        return {true, "Successfully filled " + std::to_string(changed) + " block(s)"};
    } catch (const std::exception&) {
        return {false, "Invalid coordinates or block. Usage: /fill <from> <to> <block> [mode]"};
    }
}

std::vector<std::string> FillCommand::suggest(const std::string& command, int /*cursorPos*/,
                                              const CommandSource& source) {
    const auto args = splitCommandArgs(command);
    std::vector<std::string> suggestions;
    const std::string base = args.empty() ? "/fill" : args[0];
    const std::string coords = [&]() {
        std::string c = base;
        for (size_t i = 1; i < args.size() && i <= 6; ++i) c += " " + args[i];
        return c;
    }();

    if (args.size() <= 6) {
        suggestions.push_back(coords + " ~");
        suggestions.push_back(coords + " ~ ~ ~ ~ ~ ~ minecraft:stone");
    } else if (args.size() == 7) {
        // args[6] is the block argument (may carry "[props]").
        std::string namePrefix = args[6];
        const auto lb = namePrefix.find('[');
        std::string propsSuffix;
        if (lb != std::string::npos) {
            propsSuffix = namePrefix.substr(lb);
            namePrefix.resize(lb);
        }
        const std::string head = coords + " ";
        for (const auto& name : suggestBlockNames(namePrefix)) {
            suggestions.push_back(head + name + propsSuffix);
            if (suggestions.size() >= 10) break;
        }
    } else if (args.size() == 8) {
        const std::string prefix = coords + " " + args[6] + " ";
        for (const char* mode : {"destroy", "keep", "replace"}) {
            suggestions.push_back(prefix + mode);
        }
    }
    (void)source;
    return suggestions;
}

} // namespace server::command
