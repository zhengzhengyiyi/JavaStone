#include "server/command/TeleportCommand.h"
#include "entity/PlayerEntity.h"

#include <sstream>
#include <string>

namespace server::command {

CommandResult TeleportCommand::execute(const CommandSource& source,
                                        const std::vector<std::string>& arguments) {
    if (!source.player) {
        return {false, "Teleport command requires a player source."};
    }

    // /tp <x> <y> <z>
    if (arguments.size() == 3) {
        try {
            double x = std::stod(arguments[0]);
            double y = std::stod(arguments[1]);
            double z = std::stod(arguments[2]);

            source.player->setPosition(x, y, z);

            std::ostringstream message;
            message << "Teleported to [" << x << ", " << y << ", " << z << "]";
            return {true, message.str()};
        } catch (const std::exception& e) {
            return {false, "Invalid coordinates. Usage: /tp <x> <y> <z>"};
        }
    }

    // /tp <x> <y> <z> <yaw> <pitch>
    if (arguments.size() == 5) {
        try {
            double x = std::stod(arguments[0]);
            double y = std::stod(arguments[1]);
            double z = std::stod(arguments[2]);
            float yaw = std::stof(arguments[3]);
            float pitch = std::stof(arguments[4]);

            source.player->setPosition(x, y, z, yaw, pitch);

            std::ostringstream message;
            message << "Teleported to [" << x << ", " << y << ", " << z << "] with yaw=" << yaw << ", pitch=" << pitch;
            return {true, message.str()};
        } catch (const std::exception& e) {
            return {false, "Invalid coordinates or rotation. Usage: /tp <x> <y> <z> [yaw] [pitch]"};
        }
    }

    return {false, "Usage: /tp <x> <y> <z> [yaw] [pitch]"};
}

} // namespace server::command
