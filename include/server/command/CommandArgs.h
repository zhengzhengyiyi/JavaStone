#pragma once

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

} // namespace server::command
