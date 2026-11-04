#pragma once

#include "world/structure/pool/StructurePoolElement.h"

#include <memory>
#include <string>
#include <functional>

namespace world::structure {
namespace pool {

class StructurePoolElementType {
private:
    std::string id;
    std::function<std::shared_ptr<StructurePoolElement>()> factory;

public:
    StructurePoolElementType(const std::string& id, std::function<std::shared_ptr<StructurePoolElement>()> factory)
        : id(id), factory(factory) {}

    std::shared_ptr<StructurePoolElement> create() { return factory(); }
    const std::string& getId() const { return id; }
};

namespace StructurePoolElementTypes {
    extern std::shared_ptr<StructurePoolElementType> SINGLE_POOL_ELEMENT;
    extern std::shared_ptr<StructurePoolElementType> LIST_POOL_ELEMENT;
    extern std::shared_ptr<StructurePoolElementType> FEATURE_POOL_ELEMENT;
    extern std::shared_ptr<StructurePoolElementType> EMPTY_POOL_ELEMENT;

    void initialize();
}

} // namespace pool
} // namespace world::structure
