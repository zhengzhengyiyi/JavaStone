#pragma once

#include "world/structure/pool/StructurePoolElement.h"
#include "world/structure/pool/StructurePool.h"

#include <memory>
#include <random>

namespace world::structure {
namespace pool {

class EmptyPoolElement : public StructurePoolElement {
public:
    static std::shared_ptr<EmptyPoolElement> INSTANCE;

    EmptyPoolElement();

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
