#pragma once

#include "world/structure/pool/StructurePoolElement.h"
#include "world/structure/pool/StructurePool.h"
#include "world/structure/processor/StructureProcessor.h"
#include "util/Identifier.h"

#include <vector>
#include <memory>
#include <random>

namespace world::structure {
namespace pool {

class SinglePoolElement : public StructurePoolElement {
private:
    std::shared_ptr<util::Identifier> location;
    std::vector<std::shared_ptr<processor::StructureProcessor>> processors;

public:
    SinglePoolElement(const std::string& location, StructurePool::Projection projection);
    SinglePoolElement(const std::string& location, const std::vector<std::shared_ptr<processor::StructureProcessor>>& processors,
                    StructurePool::Projection projection);

    std::vector<StructureBlockInfo> getStructureBlockInfos(StructureManager* structureManager,
                                                           const Math::BlockPos& pos,
                                                           util::BlockRotation rotation,
                                                           std::mt19937& random) override;

    Math::BlockBox getBoundingBox(StructureManager* structureManager,
                                  const Math::BlockPos& pos,
                                  util::BlockRotation rotation) override;

    bool generate(StructureManager* structureManager, IWorld* world, const Math::BlockPos& pos,
                 util::BlockRotation rotation, const Math::BlockBox& boundingBox, std::mt19937& random) override;

    std::shared_ptr<StructurePoolElementType> getType() override;

    std::string toString() const { return "Single[" + location->toString() + "]"; }
};

} // namespace pool
} // namespace world::structure
