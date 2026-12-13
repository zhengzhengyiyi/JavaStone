#include "world/structure/StructureRegistry.h"
// #include "world/structure/StructureFeature.h"
#include <algorithm>
#include <cctype>

namespace world::structure {

StructureRegistry StructureRegistry::REGISTRY;

void StructureRegistry::initialize() {
    // Register all structure names for /locate command
    // The canonical names match what players would use with /locate
    std::vector<std::string> structureNames = {
        "minecraft:village",
        "minecraft:desert_pyramid",
        "minecraft:jungle_pyramid",
        "minecraft:swamp_hut",
        "minecraft:buried_treasure",
        "minecraft:mineshaft",
        "minecraft:pillager_outpost",
        "minecraft:fortress",
        "minecraft:stronghold",
        "minecraft:ocean_ruin",
        "minecraft:igloo",
        "minecraft:monument",
        "minecraft:end_city",
        "minecraft:mansion",
        "minecraft:shipwreck",
        "minecraft:ruined_portal",
        "minecraft:nether_fossil"
    };

    for (const auto& name : structureNames) {
        std::string lowerName = name;
        std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(),
                       [](unsigned char c) { return std::tolower(c); });
        REGISTRY.structureNames[lowerName] = name;
    }
}

// void StructureRegistry::registerFeature(const std::string& name, std::shared_ptr<StructureFeature> feature) {
//     features[name] = feature;
//     std::string lowerName = name;
//     std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(),
//                    [](unsigned char c) { return std::tolower(c); });
//     structureNames[lowerName] = name;
// }

// std::shared_ptr<StructureFeature> StructureRegistry::getFeature(const std::string& name) {
//     auto it = features.find(name);
//     if (it != features.end()) {
//         return it->second;
//     }
//     return nullptr;
// }

std::string StructureRegistry::getCanonicalName(const std::string& name) {
    std::string lowerName = canonicalizeName(name);
    auto it = structureNames.find(lowerName);
    if (it != structureNames.end()) {
        return it->second;
    }
    return "";
}

bool StructureRegistry::contains(const std::string& name) {
    return structureNames.find(canonicalizeName(name)) != structureNames.end();
}

std::vector<std::string> StructureRegistry::getAllStructureNames() {
    std::vector<std::string> names;
    for (const auto& pair : structureNames) {
        names.push_back(pair.second);
    }
    return names;
}

std::string StructureRegistry::canonicalizeName(const std::string& name) {
    std::string result = name;
    // Remove minecraft: prefix if present
    if (result.rfind("minecraft:", 0) == 0) {
        result = result.substr(10);
    }
    // Convert to lowercase
    std::transform(result.begin(), result.end(), result.begin(),
                   [](unsigned char c) { return std::tolower(c); });
    return result;
}

} // namespace world::structure
