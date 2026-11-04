#pragma once

#include "world/structure/pool/StructurePoolElement.h"
#include "world/structure/pool/StructurePool.h"

#include <vector>
#include <memory>
#include <random>

namespace world::structure {
namespace pool {

class ListPoolElement : public StructurePoolElement {
private:
    std::vector<std::shared_ptr<StructurePoolElement>> elements;

public:
    ListPoolElement(const std::vector<std::shared_ptr<StructurePoolElement>>& elements,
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
};

} // namespace pool
} // namespace world::structure
