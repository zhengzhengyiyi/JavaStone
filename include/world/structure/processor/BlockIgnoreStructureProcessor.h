#pragma once

#include "world/structure/processor/StructureProcessor.h"
#include "world/structure/processor/StructureProcessorType.h"
#include "block/Block.h"

#include <vector>
#include <memory>

namespace world::structure {
namespace processor {

class BlockIgnoreStructureProcessor : public StructureProcessor {
private:
    std::vector<std::shared_ptr<block::Block>> blocks;

public:
    static std::shared_ptr<BlockIgnoreStructureProcessor> IGNORE_STRUCTURE_BLOCKS;
    static std::shared_ptr<BlockIgnoreStructureProcessor> IGNORE_AIR;
    static std::shared_ptr<BlockIgnoreStructureProcessor> IGNORE_AIR_AND_STRUCTURE_BLOCKS;

    explicit BlockIgnoreStructureProcessor(const std::vector<std::shared_ptr<block::Block>>& blocks);
    explicit BlockIgnoreStructureProcessor(const std::vector<std::shared_ptr<block::BlockState>>& blockStates);

    // Java's static instances need Blocks::AIR/STRUCTURE_BLOCK which are
    // only valid after Blocks::initialize — call from bootstrap.
    static void initializeStatics();

    std::shared_ptr<StructureBlockInfo> process(CollisionView* world,
                                               const Math::BlockPos& pos,
                                               const Math::BlockPos& pos2,
                                               const StructureBlockInfo& structureBlockInfo,
                                               const StructureBlockInfo& structureBlockInfo2,
                                               StructurePlacementData& placementData) override;

    std::shared_ptr<StructureProcessorType> getType() override;
};

} // namespace processor
} // namespace world::structure
