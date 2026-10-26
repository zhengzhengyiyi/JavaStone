#include "server/command/LocateCommand.h"

#include <cmath>
#include <sstream>

namespace server::command {
namespace {

std::string javaStructureName(const std::string& registryName) {
    if (registryName == "buried_treasure") return "Buried_Treasure";
    if (registryName == "desert_pyramid") return "Desert_Pyramid";
    if (registryName == "jungle_pyramid") return "Jungle_Pyramid";
    if (registryName == "swamp_hut") return "Swamp_Hut";
    if (registryName == "mineshaft") return "Mineshaft";
    if (registryName == "pillager_outpost") return "Pillager_Outpost";
    if (registryName == "fortress") return "Fortress";
    if (registryName == "stronghold") return "Stronghold";
    if (registryName == "ocean_ruin") return "Ocean_Ruin";
    if (registryName == "igloo") return "Igloo";
    if (registryName == "monument") return "Monument";
    if (registryName == "end_city") return "EndCity";
    if (registryName == "mansion") return "Mansion";
    if (registryName == "shipwreck") return "Shipwreck";
    if (registryName == "village") return "Village";
    return registryName;
}

} // namespace

CommandResult LocateCommand::execute(const CommandSource& source,
                                     const std::vector<std::string>& arguments) {
    if (arguments.size() != 1) {
        return {false, "Usage: /locate <Buried_Treasure|Desert_Pyramid|Jungle_Pyramid|Swamp_Hut|Mineshaft|Pillager_Outpost|Fortress|Stronghold|Ocean_Ruin|Igloo|Monument|EndCity|Mansion|Shipwreck|Village>"};
    }
    if (!source.biomeAt) return {false, "Cannot locate structures without a biome source."};

    const auto located = world::structure::StructureManager::locateStructure(
        arguments.front(), source.worldSeed, source.x, source.z, 100, source.biomeAt);
    if (!located) {
        return {false, "Could not find " + arguments.front() + " within 100 chunks."};
    }

    const int dx = located->x - source.x;
    const int dz = located->z - source.z;
    const int distance = static_cast<int>(std::sqrt(static_cast<double>(dx) * dx +
                                                    static_cast<double>(dz) * dz));
    std::ostringstream message;
    message << javaStructureName(located->name) << " at " << located->x << ", " << located->z
            << " (" << distance << " blocks)";
    return {true, message.str()};
}

} // namespace server::command
