#pragma once

#include "util/math/BlockPos.h"
#include "util/math/Box.h"
#include "util/math/ChunkPos.h"
#include "util/BlockMirror.h"
#include "util/BlockRotation.h"
#include "world/structure/Structure.h"

#include <vector>
#include <memory>
#include <random>

namespace world::structure {

namespace processor { class StructureProcessor; }

class StructurePlacementData {
private:
    util::BlockMirror mirror = util::BlockMirror::NONE;
    util::BlockRotation rotation = util::BlockRotation::NONE;
    Math::BlockPos position = Math::BlockPos(0, 0, 0);
    bool ignoreEntities = false;
    std::shared_ptr<util::math::ChunkPos> chunkPosition = nullptr;
    std::shared_ptr<Math::BlockBox> boundingBox = nullptr;
    bool placeFluids = true;
    std::shared_ptr<std::mt19937> random = nullptr;
    std::shared_ptr<int> field_15572 = nullptr;
    int field_15575 = 0;
    std::vector<std::shared_ptr<processor::StructureProcessor>> processors;
    bool field_16587 = false;

public:
    StructurePlacementData() = default;

    std::shared_ptr<StructurePlacementData> copy();
    StructurePlacementData& setMirrored(util::BlockMirror blockMirror);
    StructurePlacementData& setRotation(util::BlockRotation blockRotation);
    StructurePlacementData& setPosition(const Math::BlockPos& position);
    StructurePlacementData& setIgnoreEntities(bool bl);
    StructurePlacementData& setChunkPosition(std::shared_ptr<util::math::ChunkPos> chunkPosition);
    StructurePlacementData& setBoundingBox(std::shared_ptr<Math::BlockBox> boundingBox);
    StructurePlacementData& setRandom(std::shared_ptr<std::mt19937> random);
    StructurePlacementData& method_15131(bool bl);
    StructurePlacementData& clearProcessors();
    StructurePlacementData& addProcessor(std::shared_ptr<processor::StructureProcessor> processor);
    StructurePlacementData& removeProcessor(std::shared_ptr<processor::StructureProcessor> processor);

    util::BlockMirror getMirror() const { return mirror; }
    util::BlockRotation getRotation() const { return rotation; }
    Math::BlockPos getPosition() const { return position; }
    std::shared_ptr<std::mt19937> getRandom(const Math::BlockPos* pos);
    bool shouldIgnoreEntities() const { return ignoreEntities; }
    std::shared_ptr<Math::BlockBox> method_15124();
    bool method_16444() const { return field_16587; }
    const std::vector<std::shared_ptr<processor::StructureProcessor>>& getProcessors() const { return processors; }
    bool shouldPlaceFluids() const { return placeFluids; }

    void method_15132();
    std::vector<StructureBlockInfo> method_15121(const std::vector<std::vector<StructureBlockInfo>>& list, const Math::BlockPos* blockPos);

private:
    std::shared_ptr<Math::BlockBox> method_15117(std::shared_ptr<util::math::ChunkPos> chunkPos);
};

} // namespace world::structure
