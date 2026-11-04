#include "world/structure/pool/StructurePoolRegistry.h"

namespace world::structure {
namespace pool {

StructurePoolRegistry StructurePoolRegistry::REGISTRY;

void StructurePoolRegistry::add(std::shared_ptr<StructurePool> pool) {
    if (pool != nullptr) {
        pools[pool->getId()->toString()] = pool;
    }
}

void StructurePoolRegistry::add(const std::string& id, std::shared_ptr<StructurePool> pool) {
    pools[id] = pool;
}

std::shared_ptr<StructurePool> StructurePoolRegistry::get(const std::string& id) {
    auto it = pools.find(id);
    if (it != pools.end()) {
        return it->second;
    }
    return StructurePool::INVALID;
}

std::shared_ptr<StructurePool> StructurePoolRegistry::get(std::shared_ptr<util::Identifier> id) {
    if (id != nullptr) {
        return get(id->toString());
    }
    return StructurePool::INVALID;
}

bool StructurePoolRegistry::contains(const std::string& id) {
    return pools.find(id) != pools.end();
}

void StructurePoolRegistry::clear() {
    pools.clear();
}

} // namespace pool
} // namespace world::structure
