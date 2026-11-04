#pragma once

#include "world/structure/StructureManager.h"

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

class PlayerEntity;

namespace server::command {

struct CommandSource {
    std::int64_t worldSeed = 0;
    int x = 0;
    int z = 0;
    world::structure::BiomeLookup biomeAt;
    PlayerEntity* player = nullptr;
};

struct CommandResult {
    bool success = false;
    std::string message;
    int gameModeId = -1;
};

struct Command {
    std::string name;
    std::vector<std::string> aliases;
    std::string description;
    static std::function<CommandResult(const CommandSource&, const std::vector<std::string>&)> execute;
};

class LocateCommand : public Command {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
};

} // namespace server::command
