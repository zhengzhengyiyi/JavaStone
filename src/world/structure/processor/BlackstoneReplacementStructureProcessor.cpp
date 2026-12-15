#include "world/structure/processor/BlackstoneReplacementStructureProcessor.h"
#include "world/structure/processor/StructureProcessorType.h"
#include "world/structure/Structure.h"
#include "world/structure/processor/CollisionView.h"
#include "block/Block.h"
#include "block/Blocks.h"
#include "block/BlockState.h"

#include <memory>
#include <string>
#include <unordered_map>

namespace world::structure {
namespace processor {

namespace {

// Java replacementMap: overworld block -> blackstone counterpart.
const std::unordered_map<std::string, std::string>& replacementMap() {
    static const std::unordered_map<std::string, std::string> map = {
        {"minecraft:cobblestone", "minecraft:blackstone"},
        {"minecraft:mossy_cobblestone", "minecraft:blackstone"},
        {"minecraft:stone", "minecraft:polished_blackstone"},
        {"minecraft:stone_bricks", "minecraft:polished_blackstone_bricks"},
        {"minecraft:mossy_stone_bricks", "minecraft:polished_blackstone_bricks"},
        {"minecraft:cobblestone_stairs", "minecraft:blackstone_stairs"},
        {"minecraft:mossy_cobblestone_stairs", "minecraft:blackstone_stairs"},
        {"minecraft:stone_stairs", "minecraft:polished_blackstone_stairs"},
        {"minecraft:stone_brick_stairs", "minecraft:polished_blackstone_brick_stairs"},
        {"minecraft:mossy_stone_brick_stairs", "minecraft:polished_blackstone_brick_stairs"},
        {"minecraft:cobblestone_slab", "minecraft:blackstone_slab"},
        {"minecraft:mossy_cobblestone_slab", "minecraft:blackstone_slab"},
        {"minecraft:smooth_stone_slab", "minecraft:polished_blackstone_slab"},
        {"minecraft:stone_slab", "minecraft:polished_blackstone_slab"},
        {"minecraft:stone_brick_slab", "minecraft:polished_blackstone_brick_slab"},
        {"minecraft:mossy_stone_brick_slab", "minecraft:polished_blackstone_brick_slab"},
        {"minecraft:stone_brick_wall", "minecraft:polished_blackstone_brick_wall"},
        {"minecraft:mossy_stone_brick_wall", "minecraft:polished_blackstone_brick_wall"},
        {"minecraft:cobblestone_wall", "minecraft:blackstone_wall"},
        {"minecraft:mossy_cobblestone_wall", "minecraft:blackstone_wall"},
        {"minecraft:chiseled_stone_bricks", "minecraft:chiseled_polished_blackstone"},
        {"minecraft:cracked_stone_bricks", "minecraft:cracked_polished_blackstone_bricks"},
        {"minecraft:iron_bars", "minecraft:chain"},
    };
    return map;
}

// Java: default state of the replacement block with FACING/HALF/TYPE
// copied over when the source state has them. Java's default stairs
// state is shape=straight and slabs type=bottom, so those canonical
// props are filled in when the source didn't carry them.
block::BlockState replacementState(const block::BlockState& source,
                                   const std::string& targetName) {
    std::unordered_map<std::string, std::string> props;
    for (const char* key : {"facing", "half", "type"}) {
        const std::string value = source.getProperty(key);
        if (!value.empty()) props[key] = value;
    }
    if (targetName.size() >= 6 &&
        targetName.compare(targetName.size() - 6, 6, "_stairs") == 0 &&
        !props.count("shape")) {
        props["shape"] = "straight";
    }
    if (targetName.size() >= 5 &&
        targetName.compare(targetName.size() - 5, 5, "_slab") == 0 &&
        !props.count("type")) {
        props["type"] = "bottom";
    }
    block::BlockState state(
        block::Block::forName(targetName),
        static_cast<int>(block::Blocks::stateId(targetName, props)));
    for (const auto& [key, value] : props) state.setProperty(key, value);
    return state;
}

} // namespace

std::shared_ptr<BlackstoneReplacementStructureProcessor>
    BlackstoneReplacementStructureProcessor::INSTANCE =
        std::make_shared<BlackstoneReplacementStructureProcessor>();

std::shared_ptr<StructureBlockInfo>
BlackstoneReplacementStructureProcessor::process(
    CollisionView* world, const Math::BlockPos& pos,
    const Math::BlockPos& pos2,
    const StructureBlockInfo& structureBlockInfo,
    const StructureBlockInfo& structureBlockInfo2,
    StructurePlacementData& placementData) {
    const auto stateBlock = structureBlockInfo2.state.getBlock();
    if (!stateBlock) {
        return std::make_shared<StructureBlockInfo>(structureBlockInfo2);
    }
    const auto it = replacementMap().find(stateBlock->getIdentifier());
    if (it == replacementMap().end()) {
        return std::make_shared<StructureBlockInfo>(structureBlockInfo2);
    }
    return std::make_shared<StructureBlockInfo>(
        structureBlockInfo2.pos,
        replacementState(structureBlockInfo2.state, it->second),
        structureBlockInfo2.tag);
}

std::shared_ptr<StructureProcessorType>
BlackstoneReplacementStructureProcessor::getType() {
    return StructureProcessorTypes::BLACKSTONE_REPLACE;
}

} // namespace processor
} // namespace world::structure
