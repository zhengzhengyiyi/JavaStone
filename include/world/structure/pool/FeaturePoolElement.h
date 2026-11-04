#pragma once

#include "world/structure/pool/StructurePoolElement.h"
#include "world/structure/pool/StructurePool.h"
// #include "nbt/CompoundTag.h"

#include <memory>
#include <random>

namespace world::structure {
namespace pool {

class ConfiguredFeature;

// Placeholder for CompoundTag
class CompoundTag {
public:
    CompoundTag() = default;
};

class FeaturePoolElement : public StructurePoolElement {
private:
    std::shared_ptr<ConfiguredFeature> feature;

public:
    FeaturePoolElement(std::shared_ptr<ConfiguredFeature> configuredFeature, StructurePool::Projection projection);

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
