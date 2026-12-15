#pragma once

#include "world/structure/processor/StructureProcessor.h"

#include <memory>
#include <string>
#include <functional>

namespace world::structure {
namespace processor {

class StructureProcessorType {
private:
    std::string id;
    std::function<std::shared_ptr<StructureProcessor>()> factory;

public:
    StructureProcessorType(const std::string& id, std::function<std::shared_ptr<StructureProcessor>()> factory)
        : id(id), factory(factory) {}

    std::shared_ptr<StructureProcessor> create() { return factory(); }
    const std::string& getId() const { return id; }
};

namespace StructureProcessorTypes {
    extern std::shared_ptr<StructureProcessorType> BLOCK_IGNORE;
    extern std::shared_ptr<StructureProcessorType> BLOCK_ROT;
    extern std::shared_ptr<StructureProcessorType> GRAVITY;
    extern std::shared_ptr<StructureProcessorType> JIGSAW_REPLACEMENT;
    extern std::shared_ptr<StructureProcessorType> RULE;
    extern std::shared_ptr<StructureProcessorType> NOP;
    extern std::shared_ptr<StructureProcessorType> BLOCK_AGE;
    extern std::shared_ptr<StructureProcessorType> BLACKSTONE_REPLACE;
    extern std::shared_ptr<StructureProcessorType> LAVA_SUBMERGED_BLOCK;

    void initialize();
}

} // namespace processor
} // namespace world::structure
