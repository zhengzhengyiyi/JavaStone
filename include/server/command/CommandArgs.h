#pragma once

#include "server/command/LocateCommand.h"

#include <sstream>
#include <string>
#include <vector>

namespace server::command {

// Java-style coordinates: absolute value or ~[+/-offset] relative to base.
inline double parseCoordinateArg(const std::string& arg, double base) {
    if (!arg.empty() && arg.front() == '~') {
        const std::string offset = arg.substr(1);
        if (offset.empty() || offset == "+") return base;
        return base + std::stod(offset);
    }
    return std::stod(arg);
}

// Splits a command line like "/give stone 64" into {"/give","stone","64"}.
inline std::vector<std::string> splitCommandArgs(const std::string& command) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);
    return args;
}

// Java EntityArgumentType.players() for command handlers: resolves a
// selector (or player name) to player entities through the server hook.
// On failure returns false and fills `error` with a readable message —
// Java's "Only players may be affected" for entity-including selectors
// and "No player was found" for empty results.
inline bool resolvePlayerTargets(const CommandSource& source,
                                 const std::string& selector,
                                 std::vector<SelectorEntity>& out,
                                 std::string& error) {
    if (!source.resolveSelector) {
        error = "Command not available";
        return false;
    }
    const SelectorResult result = source.resolveSelector(selector, true);
    if (!result.ok) {
        if (result.errorKey == "argument.entity.selector.not_allowed") {
            error = "Only players may be affected";
        } else {
            error = "Invalid entity selector: " + selector;
        }
        return false;
    }
    if (!result.matched) {
        error = "No player was found";
        return false;
    }
    out = result.entities;
    return true;
}

// Java EntityArgumentType.entities() for command handlers — same shape
// as resolvePlayerTargets but allows non-player entities; empty results
// give Java's "No entity was found".
inline bool resolveEntityTargets(const CommandSource& source,
                                 const std::string& selector,
                                 std::vector<SelectorEntity>& out,
                                 std::string& error) {
    if (!source.resolveSelector) {
        error = "Command not available";
        return false;
    }
    const SelectorResult result = source.resolveSelector(selector, false);
    if (!result.ok) {
        error = "Invalid entity selector: " + selector;
        return false;
    }
    if (!result.matched) {
        error = "No entity was found";
        return false;
    }
    out = result.entities;
    return true;
}

// Convenience: true when `token` could be an entity selector at all —
// starts with '@' or names the executing player. Used by commands with
// optional target arguments (e.g. /clear [<targets>] [<item>]).
inline bool looksLikePlayerTarget(const CommandSource& source,
                                  const std::string& token) {
    return token.rfind('@', 0) == 0 ||
           (!source.playerName.empty() && token == source.playerName);
}

} // namespace server::command
