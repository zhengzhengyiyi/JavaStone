#include "server/command/TeleportCommand.h"
#include "entity/PlayerEntity.h"

#include <sstream>
#include <stdexcept>
#include <string>

namespace server::command {

namespace {

// Java-style coordinates: absolute value or ~[+/-offset] relative to base.
double parseCoordinate(const std::string& arg, double base) {
    if (!arg.empty() && arg.front() == '~') {
        const std::string offset = arg.substr(1);
        if (offset.empty() || offset == "+") return base;
        return base + std::stod(offset);
    }
    return std::stod(arg);
}

} // namespace

CommandResult TeleportCommand::execute(const CommandSource& source,
                                        const std::vector<std::string>& arguments) {
    if (!source.teleportPlayer && !source.player) {
        return {false, "Teleport command requires a player source."};
    }

    const auto teleport = [&](double x, double y, double z, float yaw, float pitch) {
        if (source.teleportPlayer) {
            source.teleportPlayer(x, y, z, yaw, pitch);
        } else if (source.player) {
            source.player->setPosition(x, y, z, yaw, pitch);
        }
    };

    try {
        if (arguments.size() == 3 || arguments.size() == 5) {
            const double x = parseCoordinate(arguments[0], source.x);
            const double y = parseCoordinate(arguments[1], source.y);
            const double z = parseCoordinate(arguments[2], source.z);
            float yaw = source.yaw;
            float pitch = source.pitch;
            if (arguments.size() == 5) {
                yaw = static_cast<float>(parseCoordinate(arguments[3], source.yaw));
                pitch = static_cast<float>(parseCoordinate(arguments[4], source.pitch));
            } else if (source.player && !source.teleportPlayer) {
                // Keep the entity's current look when no rotation is given.
                yaw = source.player->getYaw();
                pitch = source.player->getPitch();
            }

            teleport(x, y, z, yaw, pitch);

            std::ostringstream message;
            message << "Teleported to [" << x << ", " << y << ", " << z << "]";
            if (arguments.size() == 5) {
                message << " with yaw=" << yaw << ", pitch=" << pitch;
            }
            return {true, message.str()};
        }
    } catch (const std::exception&) {
        return {false, "Invalid coordinates or rotation. Usage: /tp <x> <y> <z> [yaw] [pitch]"};
    }

    return {false, "Usage: /tp <x> <y> <z> [yaw] [pitch]"};
}

std::vector<std::string> TeleportCommand::suggest(const std::string& command, int /*cursorPos*/,
                                                  const CommandSource& source) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    std::vector<std::string> suggestions;
    const std::string prefix = args.empty() ? "/tp" : args[0];
    // Suggest tilde notation and the player's current position.
    if (args.size() <= 3) {
        suggestions.push_back(prefix + " ~ ~ ~");
        suggestions.push_back(prefix + " ~ ~ ~ ~ ~");
    } else if (args.size() == 4) {
        suggestions.push_back(prefix + " ~ ~ ~ ~ ~");
    }
    if ((source.teleportPlayer || source.player) && args.size() >= 1) {
        const std::string base = args[0];
        std::ostringstream posSuggestion;
        posSuggestion << base << " " << static_cast<int>(source.x) << " "
                      << static_cast<int>(source.y) << " " << static_cast<int>(source.z);
        suggestions.push_back(posSuggestion.str());
        if (args.size() <= 3) {
            std::ostringstream posRotSuggestion;
            posRotSuggestion << base << " " << static_cast<int>(source.x) << " "
                             << static_cast<int>(source.y) << " " << static_cast<int>(source.z) << " "
                             << source.yaw << " " << source.pitch;
            suggestions.push_back(posRotSuggestion.str());
        }
    }
    return suggestions;
}

} // namespace server::command
