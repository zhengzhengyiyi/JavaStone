#pragma once

#include "world/structure/pool/StructurePool.h"
#include "util/Identifier.h"

#include <unordered_map>
#include <memory>
#include <string>

namespace world::structure {
namespace pool {

class StructurePoolRegistry {
private:
    std::unordered_map<std::string, std::shared_ptr<StructurePool>> pools;

public:
    static StructurePoolRegistry REGISTRY;

    StructurePoolRegistry() = default;

    void add(std::shared_ptr<StructurePool> pool);
    void add(const std::string& id, std::shared_ptr<StructurePool> pool);
    std::shared_ptr<StructurePool> get(const std::string& id);
    std::shared_ptr<StructurePool> get(std::shared_ptr<util::Identifier> id);
    bool contains(const std::string& id);
    void clear();
};

} // namespace pool
} // namespace world::structure
