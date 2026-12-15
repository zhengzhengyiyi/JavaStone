#include "world/structure/processor/JigsawReplacementStructureProcessor.h"
#include "world/structure/processor/StructureProcessorType.h"
#include "world/structure/Structure.h"
#include "world/structure/processor/CollisionView.h"
#include "block/Block.h"
#include "block/Blocks.h"
#include "block/BlockState.h"
#include "nbt/CompoundTag.h"
#include "server/command/BlockNames.h"

#include <string>
#include <unordered_map>

namespace world::structure {
namespace processor {

std::shared_ptr<JigsawReplacementStructureProcessor>
    JigsawReplacementStructureProcessor::INSTANCE =
        std::make_shared<JigsawReplacementStructureProcessor>();

std::shared_ptr<StructureBlockInfo> JigsawReplacementStructureProcessor::process(
    CollisionView* world, const Math::BlockPos& pos,
    const Math::BlockPos& pos2,
    const StructureBlockInfo& structureBlockInfo,
    const StructureBlockInfo& structureBlockInfo2,
    StructurePlacementData& placementData) {
    // Java: only jigsaw blocks are replaced, via their "final_state"
    // tag (a blockstate argument string). STRUCTURE_VOID removes the
    // block entirely (null return).
    const auto& state = structureBlockInfo2.state;
    const auto stateBlock = state.getBlock();
    const std::string stateName =
        stateBlock ? stateBlock->getIdentifier() : std::string();
    if (stateName != "minecraft:jigsaw") {
        return std::make_shared<StructureBlockInfo>(structureBlockInfo2);
    }
    if (!structureBlockInfo2.tag) {
        return std::make_shared<StructureBlockInfo>(structureBlockInfo2);
    }
    const std::string finalState =
        structureBlockInfo2.tag->getString("final_state");
    if (finalState.empty()) {
        return std::make_shared<StructureBlockInfo>(structureBlockInfo2);
    }

    std::string name;
    std::unordered_map<std::string, std::string> props;
    server::command::parseBlockStateArg(finalState, name, props);
    if (name.empty() || !block::Blocks::contains(name)) {
        return std::make_shared<StructureBlockInfo>(structureBlockInfo2);
    }

    block::BlockState newState(
        block::Block::forName(name),
        static_cast<int>(block::Blocks::stateId(name, props)));
    for (const auto& [key, value] : props) newState.setProperty(key, value);

    const auto newBlock = newState.getBlock();
    if (newBlock && newBlock->getIdentifier() == "minecraft:structure_void") {
        return nullptr;
    }
    return std::make_shared<StructureBlockInfo>(structureBlockInfo2.pos,
                                                newState, nullptr);
}

std::shared_ptr<StructureProcessorType>
    JigsawReplacementStructureProcessor::getType() {
    return StructureProcessorTypes::JIGSAW_REPLACEMENT;
}

} // namespace processor
} // namespace world::structure
