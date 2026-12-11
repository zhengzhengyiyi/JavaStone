#include "server/command/LocateCommand.h"
#include "world/structure/StructureRegistry.h"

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
        return {false, "Usage: /locate <structure>"};
    }
    if (!source.biomeAt) return {false, "Cannot locate structures without a biome source."};

    // Mansions sit on an 80-chunk grid and only spawn in dark forests —
    // a 100-chunk radius almost never contains one. 512 chunks (~8k
    // blocks) matches how far vanilla players typically travel to find
    // rare structures; the ring scan stays cheap because biome lookups
    // only run on grid-candidate chunks.
    const auto located = world::structure::StructureManager::locateStructure(
        arguments.front(), source.worldSeed, source.x, source.z, 512, source.biomeAt);
    if (!located) {
        return {false, "Could not find " + arguments.front() + " within 100 chunks."};
    }

    const int dx = located->x - source.x;
    const int dz = located->z - source.z;
    const int distance = static_cast<int>(std::sqrt(static_cast<double>(dx) * dx +
                                                    static_cast<double>(dz) * dz));
    std::ostringstream message;
        message << "Located " << javaStructureName(located->name) << " at [" << located->x << ", ~, "
            << located->z << "] (" << distance << " blocks)";
    return {true, message.str()};
}

std::vector<std::string> LocateCommand::suggest(const std::string& command, int /*cursorPos*/,
                                                const CommandSource& /*source*/) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    if (args.size() == 1) {
        std::vector<std::string> suggestions;
        suggestions.reserve(world::structure::StructureRegistry::REGISTRY.getAllStructureNames().size());
        for (const auto& name : world::structure::StructureRegistry::REGISTRY.getAllStructureNames()) {
            suggestions.push_back("/locate " + name);
        }
        return suggestions;
    }
    return {};
}

} // namespace server::command
