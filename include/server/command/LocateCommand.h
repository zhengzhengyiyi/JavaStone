#pragma once

#include "world/structure/StructureManager.h"

#include <cstdint>
#include <string>
#include <vector>

namespace server::command {

struct CommandSource {
    std::int64_t worldSeed = 0;
    int x = 0;
    int z = 0;
    world::structure::BiomeLookup biomeAt;
};

struct CommandResult {
    bool success = false;
    std::string message;
};

class LocateCommand {
public:
    static CommandResult execute(const CommandSource& source, const std::vector<std::string>& arguments);
};

} // namespace server::command
