#include "server/command/CloneCommand.h"
#include "server/command/BlockNames.h"
#include "server/command/CommandArgs.h"

#include <string>

namespace server::command {

namespace {

// Java CloneCommand.Mode: NORMAL rejects overlapping source/destination,
// FORCE allows it, MOVE additionally clears the copied source blocks.
constexpr int kModeNormal = 0;
constexpr int kModeForce = 1;
constexpr int kModeMove = 2;

// Java CloneCommand filter predicates: replace copies every source
// block, masked only non-air ones, filtered only states equal to the
// given block spec.
constexpr int kFilterReplace = 0;
constexpr int kFilterMasked = 1;
constexpr int kFilterFiltered = 2;

bool parseOverlapMode(const std::string& name, int& out) {
    if (name == "normal") { out = kModeNormal; return true; }
    if (name == "force") { out = kModeForce; return true; }
    if (name == "move") { out = kModeMove; return true; }
    return false;
}

} // namespace

CommandResult CloneCommand::execute(const CommandSource& source,
                                    const std::vector<std::string>& arguments) {
    if (!source.cloneBlocks) {
        return {false, "Clone requires a server source."};
    }
    if (arguments.size() < 9 || arguments.size() > 12) {
        return {false, "Usage: /clone <x1> <y1> <z1> <x2> <y2> <z2> "
                       "<x> <y> <z> [replace|masked|filtered <block>] "
                       "[force|move|normal]"};
    }

    int filterMode = kFilterReplace;
    std::string filterSpec;
    int overlapMode = kModeNormal;

    if (arguments.size() >= 10) {
        const std::string& modeName = arguments[9];
        if (modeName == "replace") {
            filterMode = kFilterReplace;
        } else if (modeName == "masked") {
            filterMode = kFilterMasked;
        } else if (modeName == "filtered") {
            filterMode = kFilterFiltered;
            if (arguments.size() < 11) {
                return {false, "Usage: /clone <from> <to> <destination> "
                               "filtered <block> [force|move|normal]"};
            }
            filterSpec = arguments[10];
        } else {
            return {false, "Invalid clone mode: " + modeName +
                              " (expected replace, masked or filtered)"};
        }
    }
    // The overlap mode literal is the last argument; for "filtered" it
    // sits after the block spec.
    const std::size_t modeIndex =
        (filterMode == kFilterFiltered) ? 11 : 10;
    if (arguments.size() > modeIndex) {
        if (!parseOverlapMode(arguments[modeIndex], overlapMode)) {
            return {false, "Invalid mode: " + arguments[modeIndex] +
                              " (expected force, move or normal)"};
        }
    }

    try {
        const int x1 = static_cast<int>(parseCoordinateArg(arguments[0], source.x));
        const int y1 = static_cast<int>(parseCoordinateArg(arguments[1], source.y));
        const int z1 = static_cast<int>(parseCoordinateArg(arguments[2], source.z));
        const int x2 = static_cast<int>(parseCoordinateArg(arguments[3], source.x));
        const int y2 = static_cast<int>(parseCoordinateArg(arguments[4], source.y));
        const int z2 = static_cast<int>(parseCoordinateArg(arguments[5], source.z));
        const int dx = static_cast<int>(parseCoordinateArg(arguments[6], source.x));
        const int dy = static_cast<int>(parseCoordinateArg(arguments[7], source.y));
        const int dz = static_cast<int>(parseCoordinateArg(arguments[8], source.z));
        return source.cloneBlocks(x1, y1, z1, x2, y2, z2,
                                  dx, dy, dz, filterMode, filterSpec,
                                  overlapMode);
    } catch (const std::exception&) {
        return {false, "Invalid coordinates. Usage: /clone <from> <to> "
                       "<destination> [mode]"};
    }
}

std::vector<std::string> CloneCommand::suggest(const std::string& command,
                                               int /*cursorPos*/,
                                               const CommandSource& source) {
    const auto args = splitCommandArgs(command);
    std::vector<std::string> suggestions;
    // args[0] is the command name; args[1..9] are the nine coordinates.
    std::string head = args.empty() ? "/clone" : args[0];
    for (size_t i = 1; i < args.size() && i <= 9; ++i) head += " " + args[i];

    if (args.size() <= 9) {
        suggestions.push_back(head + " ~");
        suggestions.push_back(head +
            " ~ ~ ~ ~ ~ ~ ~ ~ ~ replace");
        suggestions.push_back(head + " ~ ~ ~ ~ ~ ~ ~ ~ ~ masked");
    } else if (args.size() == 10) {
        // All nine coordinates present: next is the filter literal.
        const std::string prefix = head + " ";
        for (const char* mode : {"replace", "masked", "filtered"}) {
            suggestions.push_back(prefix + mode);
        }
    } else if (args.size() == 11) {
        // Filter literal typed (args[10]); suggest the overlap modes, or
        // block names once "filtered" is complete.
        const std::string prefix = head + " " + args[10] + " ";
        if (args[10] == "filtered") {
            for (const auto& name : suggestBlockNames("")) {
                suggestions.push_back(prefix + name);
                if (suggestions.size() >= 10) break;
            }
        } else {
            for (const char* mode : {"force", "move", "normal"}) {
                suggestions.push_back(prefix + mode);
            }
        }
    } else if (args.size() == 12) {
        // args[11] is the partial block spec (filtered) or overlap mode.
        const std::string prefix = head + " " + args[10] + " ";
        if (args[10] == "filtered") {
            std::string namePrefix = args[11];
            const auto lb = namePrefix.find('[');
            std::string propsSuffix;
            if (lb != std::string::npos) {
                propsSuffix = namePrefix.substr(lb);
                namePrefix.resize(lb);
            }
            for (const auto& name : suggestBlockNames(namePrefix)) {
                suggestions.push_back(prefix + name + propsSuffix);
                if (suggestions.size() >= 10) break;
            }
        } else {
            for (const char* mode : {"force", "move", "normal"}) {
                suggestions.push_back(prefix + mode);
            }
        }
    } else if (args.size() == 13 && args[10] == "filtered") {
        const std::string prefix = head + " filtered " + args[11] + " ";
        for (const char* mode : {"force", "move", "normal"}) {
            suggestions.push_back(prefix + mode);
        }
    }
    (void)source;
    return suggestions;
}

} // namespace server::command
