#pragma once

// #include "world/structure/StructureManager.h"
#include "util/Identifier.h"

#include <unordered_map>
#include <memory>
#include <string>
#include <functional>

namespace world::structure {

// Placeholder - StructureFeature not implemented
// class StructureFeature;

class StructureRegistry {
private:
    // std::unordered_map<std::string, std::shared_ptr<StructureFeature>> features;
    std::unordered_map<std::string, std::string> structureNames; // lowercase -> canonical name

public:
    static StructureRegistry REGISTRY;

    StructureRegistry() = default;

    // void registerFeature(const std::string& name, std::shared_ptr<StructureFeature> feature);
    // std::shared_ptr<StructureFeature> getFeature(const std::string& name);
    std::string getCanonicalName(const std::string& name);
    bool contains(const std::string& name);
    std::vector<std::string> getAllStructureNames();

    // Helper for /locate command
    static std::string canonicalizeName(const std::string& name);
    static void initialize();
};

} // namespace world::structure
