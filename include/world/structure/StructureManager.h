#pragma once

#include "world/structure/Structure.h"
#include "world/structure/StructureContext.h"
#include "world/structure/pool/StructurePoolRegistry.h"
#include "util/Identifier.h"

#include <optional>
#include <string>
#include <memory>
#include <unordered_map>
#include <filesystem>

namespace world::structure {

struct LocatedStructure {
    std::string name;
    int x = 0;
    int z = 0;
    int distance = 0;
};

class StructureManager {
private:
    std::unordered_map<std::string, std::shared_ptr<Structure>> structures;
    std::shared_ptr<pool::StructurePoolRegistry> poolRegistry;
    std::filesystem::path structureBasePath;

public:
    StructureManager();
    explicit StructureManager(const std::filesystem::path& structureBasePath);
    virtual ~StructureManager() = default;

    static void generateStructures(StructureContext& context);
    static std::optional<LocatedStructure> locateStructure(const std::string& name,
                                                           std::int64_t worldSeed,
                                                           int originX, int originZ,
                                                           int radiusChunks,
                                                           const BiomeLookup& biomeAt);

    std::shared_ptr<Structure> getStructureOrBlank(const std::string& id);
    std::shared_ptr<Structure> getStructure(const std::string& id);
    void unloadStructure(const std::string& id);
    std::shared_ptr<pool::StructurePoolRegistry> getPoolRegistry() const { return poolRegistry; }
};

} // namespace world::structure
