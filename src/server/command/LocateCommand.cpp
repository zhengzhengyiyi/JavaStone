#include "server/command/LocateCommand.h"
#include "world/gen/BiomeRegistry.h"
#include "world/structure/StructureRegistry.h"

#include <algorithm>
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
    if (registryName == "ruined_portal") return "Ruined_Portal";
    if (registryName == "nether_fossil") return "Nether_Fossil";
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

    // Java ServerWorld.locateStructure is called with radius 100 chunks.
    const auto located = world::structure::StructureManager::locateStructure(
        arguments.front(), source.worldSeed, source.x, source.z, 100, source.biomeAt);
    if (!located) {
        return {false, "Could not find the structure"};
    }

    const int dx = located->x - source.x;
    const int dz = located->z - source.z;
    const int distance = static_cast<int>(std::sqrt(static_cast<double>(dx) * dx +
                                                    static_cast<double>(dz) * dz));
    std::ostringstream message;
        message << "The nearest " << javaStructureName(located->name) << " is at [" << located->x << ", ~, "
            << located->z << "] (" << distance << " blocks away)";
    return {true, message.str()};
}

CommandResult LocateCommand::executeBiome(const CommandSource& source,
                                          const std::vector<std::string>& arguments) {
    if (arguments.size() != 1) {
        return {false, "Usage: /locatebiome <biome>"};
    }
    if (!source.biomeAt) return {false, "Cannot locate biomes without a biome source."};

    std::string target = arguments.front();
    if (target.rfind("minecraft:", 0) == 0) target.erase(0, 10);

    // Java LocateBiomeCommand validates the id against Registry.BIOME.
    const bool known = std::any_of(world::gen::BiomeRegistry::all().begin(),
                                   world::gen::BiomeRegistry::all().end(),
                                   [&](const world::gen::BiomeDefinition& b) {
                                       return b.name == target;
                                   });
    if (!known) {
        return {false, "Invalid biome '" + arguments.front() + "'"};
    }

    // Java BiomeSource.locateBiome(x, y, z, 6400, 8, ..., firstHit):
    // block coords are shifted to 4-block "quart" cells, the radius is
    // 6400>>2 = 1600 cells, and only the perimeter of each square ring
    // (step 8 cells = 32 blocks) is sampled. The first match on the
    // innermost ring wins.
    const int cellX = source.x >> 2;
    const int cellZ = source.z >> 2;
    constexpr int kRadiusCells = 6400 >> 2;  // 1600
    constexpr int kStep = 8;                 // 8 quart cells = 32 blocks

    for (int p = 0; p <= kRadiusCells; p += kStep) {
        for (int q = -p; q <= p; q += kStep) {
            for (int r = -p; r <= p; r += kStep) {
                // bl=true in Java: only the ring perimeter is tested.
                if (std::abs(q) != p && std::abs(r) != p) continue;
                const int wx = (cellX + r) * 4;
                const int wz = (cellZ + q) * 4;
                if (source.biomeAt(wx, wz).name != target) continue;

                const int dx = wx - source.x;
                const int dz = wz - source.z;
                const int distance = static_cast<int>(std::sqrt(
                    static_cast<double>(dx) * dx + static_cast<double>(dz) * dz));
                std::ostringstream message;
                message << "The nearest " << target << " is at [" << wx << ", ~, "
                        << wz << "] (" << distance << " blocks away)";
                return {true, message.str()};
            }
        }
    }
    return {false, "Could not find any biomes of type " + target};
}

std::vector<std::string> LocateCommand::suggestBiome(const std::string& command,
                                                     int /*cursorPos*/,
                                                     const CommandSource& /*source*/) {
    std::istringstream iss(command);
    std::string token;
    std::vector<std::string> args;
    while (iss >> token) args.push_back(token);

    if (args.size() == 1) {
        std::vector<std::string> suggestions;
        suggestions.reserve(world::gen::BiomeRegistry::all().size());
        for (const auto& biome : world::gen::BiomeRegistry::all()) {
            suggestions.push_back("/locatebiome " + biome.name);
        }
        return suggestions;
    }
    return {};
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
