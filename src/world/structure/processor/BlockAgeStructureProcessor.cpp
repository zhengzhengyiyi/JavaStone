#include "world/structure/processor/BlockAgeStructureProcessor.h"
#include "world/structure/processor/StructureProcessorType.h"
#include "world/structure/Structure.h"
#include "world/structure/processor/CollisionView.h"
#include "block/Block.h"
#include "block/Blocks.h"
#include "block/BlockState.h"

#include <memory>
#include <random>
#include <string>
#include <vector>

namespace world::structure {
namespace processor {

namespace {

std::string blockName(const block::BlockState& state) {
    const auto block = state.getBlock();
    return block ? block->getIdentifier() : std::string();
}

bool endsWith(const std::string& s, const char* suffix) {
    const std::size_t n = std::char_traits<char>::length(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

block::BlockState makeState(const std::string& name,
                            std::unordered_map<std::string, std::string> props) {
    block::BlockState state(
        block::Block::forName(name),
        static_cast<int>(block::Blocks::stateId(name, props)));
    for (const auto& [key, value] : props) state.setProperty(key, value);
    return state;
}

block::BlockState defaultState(const std::string& name) {
    std::unordered_map<std::string, std::string> props;
    if (endsWith(name, "_stairs")) {
        props["facing"] = "north";
        props["half"] = "bottom";
        props["shape"] = "straight";
    } else if (endsWith(name, "_slab")) {
        props["type"] = "bottom";
    }
    return makeState(name, props);
}

// Java randomStairProperties: random horizontal facing + random half.
block::BlockState randomStairProperties(std::mt19937& random,
                                        const std::string& stairsName) {
    static const char* facings[] = {"north", "south", "east", "west"};
    static const char* halves[] = {"top", "bottom"};
    std::uniform_int_distribution<int> facingDist(0, 3);
    std::uniform_int_distribution<int> halfDist(0, 1);
    std::unordered_map<std::string, std::string> props;
    props["facing"] = facings[facingDist(random)];
    props["half"] = halves[halfDist(random)];
    props["shape"] = "straight";
    return makeState(stairsName, props);
}

float nextFloat(std::mt19937& random) {
    return std::uniform_real_distribution<float>(0.0f, 1.0f)(random);
}

// Java process(random, regularStates, mossyStates).
block::BlockState agedProcess(std::mt19937& random, float mossiness,
                              const std::vector<block::BlockState>& regular,
                              const std::vector<block::BlockState>& mossy) {
    const auto& pool = nextFloat(random) < mossiness ? mossy : regular;
    std::uniform_int_distribution<std::size_t> dist(0, pool.size() - 1);
    return pool[dist(random)];
}

} // namespace

std::shared_ptr<StructureBlockInfo> BlockAgeStructureProcessor::process(
    CollisionView* world, const Math::BlockPos& pos,
    const Math::BlockPos& pos2,
    const StructureBlockInfo& structureBlockInfo,
    const StructureBlockInfo& structureBlockInfo2,
    StructurePlacementData& placementData) {
    auto random = placementData.getRandom(&structureBlockInfo2.pos);
    const block::BlockState& state = structureBlockInfo2.state;
    const std::string name = blockName(state);

    block::BlockState result;
    bool hasResult = false;

    if (name == "minecraft:stone_bricks" || name == "minecraft:stone" ||
        name == "minecraft:chiseled_stone_bricks") {
        // Java processBlocks: 50% bail, then aged pick.
        if (nextFloat(*random) < 0.5f) {
            const std::vector<block::BlockState> regular = {
                defaultState("minecraft:cracked_stone_bricks"),
                randomStairProperties(*random, "minecraft:stone_brick_stairs")};
            const std::vector<block::BlockState> mossy = {
                defaultState("minecraft:mossy_stone_bricks"),
                randomStairProperties(*random,
                                      "minecraft:mossy_stone_brick_stairs")};
            result = agedProcess(*random, mossiness, regular, mossy);
            hasResult = true;
        }
    } else if (endsWith(name, "_stairs")) {
        // Java processStairs: 50% bail; mossy stairs keep source
        // facing/half, everything else is a default slab.
        if (nextFloat(*random) < 0.5f) {
            const std::string facing = state.getProperty("facing");
            const std::string half = state.getProperty("half");
            std::unordered_map<std::string, std::string> stairProps;
            if (!facing.empty()) stairProps["facing"] = facing;
            if (!half.empty()) stairProps["half"] = half;
            stairProps["shape"] = "straight";
            const std::vector<block::BlockState> regular = {
                defaultState("minecraft:stone_slab"),
                defaultState("minecraft:stone_brick_slab")};
            const std::vector<block::BlockState> mossy = {
                makeState("minecraft:mossy_stone_brick_stairs", stairProps),
                defaultState("minecraft:mossy_stone_brick_slab")};
            result = agedProcess(*random, mossiness, regular, mossy);
            hasResult = true;
        }
    } else if (endsWith(name, "_slab")) {
        // Java processSlabs.
        if (nextFloat(*random) < mossiness) {
            result = defaultState("minecraft:mossy_stone_brick_slab");
            hasResult = true;
        }
    } else if (endsWith(name, "_wall")) {
        // Java processWalls.
        if (nextFloat(*random) < mossiness) {
            result = defaultState("minecraft:mossy_stone_brick_wall");
            hasResult = true;
        }
    } else if (name == "minecraft:obsidian") {
        // Java processObsidian.
        if (nextFloat(*random) < 0.15f) {
            result = defaultState("minecraft:crying_obsidian");
            hasResult = true;
        }
    }

    if (!hasResult) {
        return std::make_shared<StructureBlockInfo>(structureBlockInfo2);
    }
    return std::make_shared<StructureBlockInfo>(
        structureBlockInfo2.pos, result, structureBlockInfo2.tag);
}

std::shared_ptr<StructureProcessorType> BlockAgeStructureProcessor::getType() {
    return StructureProcessorTypes::BLOCK_AGE;
}

} // namespace processor
} // namespace world::structure
