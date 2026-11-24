#include "block/Blocks.h"
#include "block/Block.h"
#include "block/BlockClass.h"
#include "block/JigsawBlock.h"

#include <algorithm>
#include <array>
#include <mutex>
#include <stdexcept>
#include <system_error>
#include <unordered_map>

namespace block {

std::shared_ptr<class Block> Blocks::AIR;
std::shared_ptr<class Block> Blocks::BEDROCK;
std::shared_ptr<class Block> Blocks::STONE;
std::shared_ptr<class Block> Blocks::DIRT;
std::shared_ptr<class Block> Blocks::GRASS_BLOCK;
std::shared_ptr<class Block> Blocks::WATER;
std::shared_ptr<class Block> Blocks::GRANITE;
std::shared_ptr<class Block> Blocks::DIORITE;
std::shared_ptr<class Block> Blocks::ANDESITE;
std::shared_ptr<class Block> Blocks::COARSE_DIRT;
std::shared_ptr<class Block> Blocks::PODZOL;
std::shared_ptr<class Block> Blocks::SAND;
std::shared_ptr<class Block> Blocks::GRAVEL;
std::shared_ptr<class Block> Blocks::RED_SAND;
std::shared_ptr<class Block> Blocks::SANDSTONE;
std::shared_ptr<class Block> Blocks::SNOW_BLOCK;
std::shared_ptr<class Block> Blocks::MYCELIUM;
std::shared_ptr<class Block> Blocks::ICE;
std::shared_ptr<class Block> Blocks::CLAY;
std::shared_ptr<class Block> Blocks::COBBLESTONE;
std::shared_ptr<class Block> Blocks::MOSSY_COBBLESTONE;
std::shared_ptr<class Block> Blocks::OAK_PLANKS;
std::shared_ptr<class Block> Blocks::OAK_LOG;
std::shared_ptr<class Block> Blocks::STRIPPED_OAK_LOG;
std::shared_ptr<class Block> Blocks::OAK_STAIRS;
std::shared_ptr<class Block> Blocks::GLASS_PANE;
std::shared_ptr<class Block> Blocks::WHITE_TERRACOTTA;
std::shared_ptr<class Block> Blocks::COBWEB;
std::shared_ptr<class Block> Blocks::STRUCTURE_BLOCK;
std::shared_ptr<class Block> Blocks::JIGSAW;
std::shared_ptr<class Block> Blocks::STRUCTURE_VOID;
std::shared_ptr<class Block> Blocks::TORCH;
std::shared_ptr<class Block> Blocks::WALL_TORCH;
std::shared_ptr<class Block> Blocks::GRASS_PATH;
std::shared_ptr<class Block> Blocks::OAK_FENCE;
std::shared_ptr<class Block> Blocks::SPRUCE_FENCE;
std::shared_ptr<class Block> Blocks::BIRCH_FENCE;
std::shared_ptr<class Block> Blocks::JUNGLE_FENCE;
std::shared_ptr<class Block> Blocks::ACACIA_FENCE;
std::shared_ptr<class Block> Blocks::DARK_OAK_FENCE;
std::shared_ptr<class Block> Blocks::NETHER_BRICK_FENCE;
std::shared_ptr<class Block> Blocks::LADDER;
std::shared_ptr<class Block> Blocks::IRON_BARS;
std::shared_ptr<class Block> Blocks::NETHER_BRICKS;
std::shared_ptr<class Block> Blocks::PURPUR_BLOCK;
std::shared_ptr<class Block> Blocks::END_STONE_BRICKS;
std::shared_ptr<class Block> Blocks::WHEAT;
std::shared_ptr<class Block> Blocks::CARROTS;
std::shared_ptr<class Block> Blocks::POTATOES;
std::shared_ptr<class Block> Blocks::BEETROOTS;
std::shared_ptr<class Block> Blocks::DOOR;
std::shared_ptr<class Block> Blocks::BRICKS;
std::shared_ptr<class Block> Blocks::CHEST;
std::shared_ptr<class Block> Blocks::DISPENSER;
std::shared_ptr<class Block> Blocks::SMOOTH_SANDSTONE;
std::shared_ptr<class Block> Blocks::CUT_SANDSTONE;
std::shared_ptr<class Block> Blocks::TERRACOTTA;
std::shared_ptr<class Block> Blocks::SMOOTH_SANDSTONE_STAIRS;
std::shared_ptr<class Block> Blocks::SMOOTH_SANDSTONE_SLAB;
std::shared_ptr<class Block> Blocks::MELON_STEM;
std::shared_ptr<class Block> Blocks::ACACIA_PLANKS;
std::shared_ptr<class Block> Blocks::ACACIA_STAIRS;
std::shared_ptr<class Block> Blocks::ACACIA_LOG;
std::shared_ptr<class Block> Blocks::ACACIA_WOOD;
std::shared_ptr<class Block> Blocks::ORANGE_TERRACOTTA;
std::shared_ptr<class Block> Blocks::YELLOW_TERRACOTTA;
std::shared_ptr<class Block> Blocks::RED_TERRACOTTA;
std::shared_ptr<class Block> Blocks::SPRUCE_PLANKS;
std::shared_ptr<class Block> Blocks::SPRUCE_SLAB;
std::shared_ptr<class Block> Blocks::STRIPPED_SPRUCE_LOG;
std::shared_ptr<class Block> Blocks::STRIPPED_SPRUCE_WOOD;
std::shared_ptr<class Block> Blocks::BROWN_STAINED_GLASS_PANE;
std::shared_ptr<class Block> Blocks::LANTERN;
std::shared_ptr<class Block> Blocks::PUMPKIN_STEM;
std::shared_ptr<class Block> Blocks::SMOOTH_SANDSTONE_WALL;
std::shared_ptr<class Block> Blocks::SANDSTONE_WALL;
std::shared_ptr<class Block> Blocks::CAMPFIRE;
std::shared_ptr<class Block> Blocks::PINE;
std::shared_ptr<class Block> Blocks::ACACIA_FENCE_GATE;
std::shared_ptr<class Block> Blocks::BIRCH_FENCE_GATE;
std::shared_ptr<class Block> Blocks::DARK_OAK_FENCE_GATE;
std::shared_ptr<class Block> Blocks::JUNGLE_FENCE_GATE;
std::shared_ptr<class Block> Blocks::OAK_FENCE_GATE;
std::shared_ptr<class Block> Blocks::SPRUCE_FENCE_GATE;
std::shared_ptr<class Block> Blocks::SPRUCE_LOG;
std::shared_ptr<class Block> Blocks::BIRCH_LOG;
std::shared_ptr<class Block> Blocks::JUNGLE_LOG;
std::shared_ptr<class Block> Blocks::DARK_OAK_LOG;
std::shared_ptr<class Block> Blocks::MELON;
std::shared_ptr<class Block> Blocks::PUMPKIN;
std::shared_ptr<class Block> Blocks::SWEET_BERRY_BUSH;
std::shared_ptr<class Block> Blocks::SANDSTONE_STAIRS;
std::shared_ptr<class Block> Blocks::SANDSTONE_SLAB;

namespace {

// Seed entries for the block registry — the fixed BlockId table. Runtime
// entries (asset blockstates, state variants) are appended to registry().
const std::vector<BlockDefinition> seedDefinitions = {
    {BlockId::AIR, "minecraft:air", false, false, false, false},
    {BlockId::BEDROCK, "minecraft:bedrock", true, false, false, false},
    {BlockId::STONE, "minecraft:stone", true, false, true, false},
    {BlockId::DIRT, "minecraft:dirt", true, false, false, true},
    {BlockId::GRASS_BLOCK, "minecraft:grass_block", true, false, false, true},
    {BlockId::WATER, "minecraft:water", false, true, false, false},
    {BlockId::GRANITE, "minecraft:granite", true, false, true, false},
    {BlockId::DIORITE, "minecraft:diorite", true, false, true, false},
    {BlockId::ANDESITE, "minecraft:andesite", true, false, true, false},
    {BlockId::COARSE_DIRT, "minecraft:coarse_dirt", true, false, false, true},
    {BlockId::PODZOL, "minecraft:podzol", true, false, false, true},
    {BlockId::SAND, "minecraft:sand", true, false, false, false},
    {BlockId::GRAVEL, "minecraft:gravel", true, false, false, false},
    {BlockId::RED_SAND, "minecraft:red_sand", true, false, false, false},
    {BlockId::SANDSTONE, "minecraft:sandstone", true, false, true, false},
    {BlockId::SNOW_BLOCK, "minecraft:snow_block", true, false, false, false},
    {BlockId::MYCELIUM, "minecraft:mycelium", true, false, false, true},
    {BlockId::ICE, "minecraft:ice", true, false, false, false, 0.98f},
    {BlockId::CLAY, "minecraft:clay", true, false, false, false},
    {BlockId::COBBLESTONE, "minecraft:cobblestone", true, false, true, false},
    {BlockId::MOSSY_COBBLESTONE, "minecraft:mossy_cobblestone", true, false, true, false},
    {BlockId::OAK_PLANKS, "minecraft:oak_planks", true, false, false, false},
    {BlockId::OAK_LOG, "minecraft:oak_log", true, false, false, false},
    {BlockId::STRIPPED_OAK_LOG, "minecraft:stripped_oak_log", true, false, false, false},
    {BlockId::OAK_STAIRS, "minecraft:oak_stairs", false, false, false, false},
    {BlockId::GLASS_PANE, "minecraft:glass_pane", false, false, false, false},
    {BlockId::WHITE_TERRACOTTA, "minecraft:white_terracotta", true, false, false, false},
    {BlockId::COBWEB, "minecraft:cobweb", false, false, false, false},
    {BlockId::STRUCTURE_BLOCK, "minecraft:structure_block", true, false, false, false},
    {BlockId::JIGSAW, "minecraft:jigsaw", true, false, false, false},
    {BlockId::STRUCTURE_VOID, "minecraft:structure_void", false, false, false, false},
    {BlockId::TORCH, "minecraft:torch", false, false, false, false},
    {BlockId::WALL_TORCH, "minecraft:wall_torch", false, false, false, false},
    {BlockId::GRASS_PATH, "minecraft:grass_path", true, false, false, true},
    {BlockId::OAK_FENCE, "minecraft:oak_fence", true, false, false, false},
    {BlockId::SPRUCE_FENCE, "minecraft:spruce_fence", true, false, false, false},
    {BlockId::BIRCH_FENCE, "minecraft:birch_fence", true, false, false, false},
    {BlockId::JUNGLE_FENCE, "minecraft:jungle_fence", true, false, false, false},
    {BlockId::ACACIA_FENCE, "minecraft:acacia_fence", true, false, false, false},
    {BlockId::DARK_OAK_FENCE, "minecraft:dark_oak_fence", true, false, false, false},
    {BlockId::NETHER_BRICK_FENCE, "minecraft:nether_brick_fence", true, false, false, false},
    {BlockId::LADDER, "minecraft:ladder", false, false, false, false},
    {BlockId::IRON_BARS, "minecraft:iron_bars", false, false, false, false},
    {BlockId::NETHER_BRICKS, "minecraft:nether_bricks", true, false, true, false},
    {BlockId::PURPUR_BLOCK, "minecraft:purpur_block", true, false, true, false},
    {BlockId::END_STONE_BRICKS, "minecraft:end_stone_bricks", true, false, true, false},
    {BlockId::WHEAT, "minecraft:wheat", false, false, false, false},
    {BlockId::CARROTS, "minecraft:carrots", false, false, false, false},
    {BlockId::POTATOES, "minecraft:potatoes", false, false, false, false},
    {BlockId::BEETROOTS, "minecraft:beetroots", false, false, false, false},
    {BlockId::DOOR, "minecraft:oak_door", false, false, false, false},
    {BlockId::BRICKS, "minecraft:bricks", true, false, true, false},
    {BlockId::CHEST, "minecraft:chest", true, false, false, false},
    {BlockId::DISPENSER, "minecraft:dispenser", true, false, false, false},
    {BlockId::SMOOTH_SANDSTONE, "minecraft:smooth_sandstone", true, false, true, false},
    {BlockId::CUT_SANDSTONE, "minecraft:cut_sandstone", true, false, true, false},
    {BlockId::TERRACOTTA, "minecraft:terracotta", true, false, false, false},
    {BlockId::SMOOTH_SANDSTONE_STAIRS, "minecraft:smooth_sandstone_stairs", false, false, false, false},
    {BlockId::SMOOTH_SANDSTONE_SLAB, "minecraft:smooth_sandstone_slab", false, false, false, false},
    {BlockId::MELON_STEM, "minecraft:melon_stem", false, false, false, false},
    {BlockId::ACACIA_PLANKS, "minecraft:acacia_planks", true, false, false, false},
    {BlockId::ACACIA_STAIRS, "minecraft:acacia_stairs", false, false, false, false},
    {BlockId::ACACIA_LOG, "minecraft:acacia_log", true, false, false, false},
    {BlockId::ACACIA_WOOD, "minecraft:acacia_wood", true, false, false, false},
    {BlockId::ORANGE_TERRACOTTA, "minecraft:orange_terracotta", true, false, false, false},
    {BlockId::YELLOW_TERRACOTTA, "minecraft:yellow_terracotta", true, false, false, false},
    {BlockId::RED_TERRACOTTA, "minecraft:red_terracotta", true, false, false, false},
    {BlockId::SPRUCE_PLANKS, "minecraft:spruce_planks", true, false, false, false},
    {BlockId::SPRUCE_SLAB, "minecraft:spruce_slab", false, false, false, false},
    {BlockId::STRIPPED_SPRUCE_LOG, "minecraft:stripped_spruce_log", true, false, false, false},
    {BlockId::STRIPPED_SPRUCE_WOOD, "minecraft:stripped_spruce_wood", true, false, false, false},
    {BlockId::BROWN_STAINED_GLASS_PANE, "minecraft:brown_stained_glass_pane", false, false, false, false},
    {BlockId::LANTERN, "minecraft:lantern", false, false, false, false},
    {BlockId::PUMPKIN_STEM, "minecraft:pumpkin_stem", false, false, false, false},
    {BlockId::SMOOTH_SANDSTONE_WALL, "minecraft:smooth_sandstone_wall", false, false, false, false},
    {BlockId::SANDSTONE_WALL, "minecraft:sandstone_wall", false, false, false, false},
    {BlockId::CAMPFIRE, "minecraft:campfire", true, false, false, false},
    {BlockId::PINE, "minecraft:pine", true, false, false, false},
    {BlockId::ACACIA_FENCE_GATE, "minecraft:acacia_fence_gate", false, false, false, false},
    {BlockId::BIRCH_FENCE_GATE, "minecraft:birch_fence_gate", false, false, false, false},
    {BlockId::DARK_OAK_FENCE_GATE, "minecraft:dark_oak_fence_gate", false, false, false, false},
    {BlockId::JUNGLE_FENCE_GATE, "minecraft:jungle_fence_gate", false, false, false, false},
    {BlockId::OAK_FENCE_GATE, "minecraft:oak_fence_gate", false, false, false, false},
    {BlockId::SPRUCE_FENCE_GATE, "minecraft:spruce_fence_gate", false, false, false, false},
    {BlockId::SPRUCE_LOG, "minecraft:spruce_log", true, false, false, false},
    {BlockId::BIRCH_LOG, "minecraft:birch_log", true, false, false, false},
    {BlockId::JUNGLE_LOG, "minecraft:jungle_log", true, false, false, false},
    {BlockId::DARK_OAK_LOG, "minecraft:dark_oak_log", true, false, false, false},
    {BlockId::MELON, "minecraft:melon", true, false, false, false},
    {BlockId::PUMPKIN, "minecraft:pumpkin", true, false, false, false},
    {BlockId::SWEET_BERRY_BUSH, "minecraft:sweet_berry_bush", false, false, false, false},
    {BlockId::SANDSTONE_STAIRS, "minecraft:sandstone_stairs", false, false, false, false},
    {BlockId::SANDSTONE_SLAB, "minecraft:sandstone_slab", false, false, false, false},
    {BlockId::OBSIDIAN, "minecraft:obsidian", true, false, true, false},
    {BlockId::LAVA, "minecraft:lava", false, true, false, false},
    {BlockId::FIRE, "minecraft:fire", false, false, false, false},
    {BlockId::NETHER_PORTAL, "minecraft:nether_portal", false, false, false, false},
    {BlockId::NETHERRACK, "minecraft:netherrack", true, false, true, false},
    {BlockId::SOUL_SAND, "minecraft:soul_sand", true, false, false, false, 0.8f},
    {BlockId::GLOWSTONE, "minecraft:glowstone", true, false, true, false},
    {BlockId::NETHER_QUARTZ_ORE, "minecraft:nether_quartz_ore", true, false, true, false},
    {BlockId::END_PORTAL, "minecraft:end_portal", false, false, false, false},
    {BlockId::END_PORTAL_FRAME, "minecraft:end_portal_frame", false, false, false, false},
    {BlockId::END_STONE, "minecraft:end_stone", true, false, true, false},
    {BlockId::STONE_BRICKS, "minecraft:stone_bricks", true, false, true, false},
    {BlockId::MOSSY_STONE_BRICKS, "minecraft:mossy_stone_bricks", true, false, true, false},
    {BlockId::CRACKED_STONE_BRICKS, "minecraft:cracked_stone_bricks", true, false, true, false},
    {BlockId::CHISELED_STONE_BRICKS, "minecraft:chiseled_stone_bricks", true, false, true, false},
    {BlockId::NETHER_BRICK_STAIRS, "minecraft:nether_brick_stairs", false, false, true, false},
    {BlockId::DRAGON_EGG, "minecraft:dragon_egg", true, false, false, false}
};

bool containsName(const std::string& name) {
    return Blocks::registry().contains(name);
}

}

util::Registry<BlockDefinition>& Blocks::registry() {
    // Registry is non-copyable (internal shared_mutex) and may be hit
    // concurrently, so populate the function-local static in place.
    static util::Registry<BlockDefinition> reg;
    static std::once_flag once;
    std::call_once(once, [&] {
        for (const BlockDefinition& def : seedDefinitions)
            reg.registerObject(def.name, def);
    });
    return reg;
}

void Blocks::initializeBlocks() {
    auto settings = Block::Settings::of();
    AIR = std::make_shared<Block>(&settings);
    BEDROCK = std::make_shared<Block>(&settings);
    STONE = std::make_shared<Block>(&settings);
    DIRT = std::make_shared<Block>(&settings);
    GRASS_BLOCK = std::make_shared<Block>(&settings);
    WATER = std::make_shared<Block>(&settings);
    GRANITE = std::make_shared<Block>(&settings);
    DIORITE = std::make_shared<Block>(&settings);
    ANDESITE = std::make_shared<Block>(&settings);
    COARSE_DIRT = std::make_shared<Block>(&settings);
    PODZOL = std::make_shared<Block>(&settings);
    SAND = std::make_shared<Block>(&settings);
    GRAVEL = std::make_shared<Block>(&settings);
    RED_SAND = std::make_shared<Block>(&settings);
    SANDSTONE = std::make_shared<Block>(&settings);
    SNOW_BLOCK = std::make_shared<Block>(&settings);
    MYCELIUM = std::make_shared<Block>(&settings);
    ICE = std::make_shared<Block>(&settings);
    CLAY = std::make_shared<Block>(&settings);
    COBBLESTONE = std::make_shared<Block>(&settings);
    MOSSY_COBBLESTONE = std::make_shared<Block>(&settings);
    OAK_PLANKS = std::make_shared<Block>(&settings);
    OAK_LOG = std::make_shared<Block>(&settings);
    STRIPPED_OAK_LOG = std::make_shared<Block>(&settings);
    OAK_STAIRS = std::make_shared<Block>(&settings);
    GLASS_PANE = std::make_shared<Block>(&settings);
    WHITE_TERRACOTTA = std::make_shared<Block>(&settings);
    COBWEB = std::make_shared<Block>(&settings);
    STRUCTURE_BLOCK = std::make_shared<Block>(&settings);
    auto jigsawSettings = Block::Settings::of();
    JIGSAW = std::make_shared<JigsawBlock>(&jigsawSettings);
    STRUCTURE_VOID = std::make_shared<Block>(&settings);
    TORCH = std::make_shared<Block>(&settings);
    WALL_TORCH = std::make_shared<Block>(&settings);
    GRASS_PATH = std::make_shared<Block>(&settings);
    OAK_FENCE = std::make_shared<Block>(&settings);
    SPRUCE_FENCE = std::make_shared<Block>(&settings);
    BIRCH_FENCE = std::make_shared<Block>(&settings);
    JUNGLE_FENCE = std::make_shared<Block>(&settings);
    ACACIA_FENCE = std::make_shared<Block>(&settings);
    DARK_OAK_FENCE = std::make_shared<Block>(&settings);
    NETHER_BRICK_FENCE = std::make_shared<Block>(&settings);
    LADDER = std::make_shared<Block>(&settings);
    IRON_BARS = std::make_shared<Block>(&settings);
    NETHER_BRICKS = std::make_shared<Block>(&settings);
    PURPUR_BLOCK = std::make_shared<Block>(&settings);
    END_STONE_BRICKS = std::make_shared<Block>(&settings);
    WHEAT = std::make_shared<Block>(&settings);
    CARROTS = std::make_shared<Block>(&settings);
    POTATOES = std::make_shared<Block>(&settings);
    BEETROOTS = std::make_shared<Block>(&settings);
    DOOR = std::make_shared<Block>(&settings);
    BRICKS = std::make_shared<Block>(&settings);
    CHEST = std::make_shared<Block>(&settings);
    DISPENSER = std::make_shared<Block>(&settings);
    SMOOTH_SANDSTONE = std::make_shared<Block>(&settings);
    CUT_SANDSTONE = std::make_shared<Block>(&settings);
    TERRACOTTA = std::make_shared<Block>(&settings);
    SMOOTH_SANDSTONE_STAIRS = std::make_shared<Block>(&settings);
    SMOOTH_SANDSTONE_SLAB = std::make_shared<Block>(&settings);
    MELON_STEM = std::make_shared<Block>(&settings);
    ACACIA_PLANKS = std::make_shared<Block>(&settings);
    ACACIA_STAIRS = std::make_shared<Block>(&settings);
    ACACIA_LOG = std::make_shared<Block>(&settings);
    ACACIA_WOOD = std::make_shared<Block>(&settings);
    ORANGE_TERRACOTTA = std::make_shared<Block>(&settings);
    YELLOW_TERRACOTTA = std::make_shared<Block>(&settings);
    RED_TERRACOTTA = std::make_shared<Block>(&settings);
    SPRUCE_PLANKS = std::make_shared<Block>(&settings);
    SPRUCE_SLAB = std::make_shared<Block>(&settings);
    STRIPPED_SPRUCE_LOG = std::make_shared<Block>(&settings);
    STRIPPED_SPRUCE_WOOD = std::make_shared<Block>(&settings);
    BROWN_STAINED_GLASS_PANE = std::make_shared<Block>(&settings);
    LANTERN = std::make_shared<Block>(&settings);
    PUMPKIN_STEM = std::make_shared<Block>(&settings);
    SMOOTH_SANDSTONE_WALL = std::make_shared<Block>(&settings);
    SANDSTONE_WALL = std::make_shared<Block>(&settings);
    CAMPFIRE = std::make_shared<Block>(&settings);
    PINE = std::make_shared<Block>(&settings);
    ACACIA_FENCE_GATE = std::make_shared<Block>(&settings);
    BIRCH_FENCE_GATE = std::make_shared<Block>(&settings);
    DARK_OAK_FENCE_GATE = std::make_shared<Block>(&settings);
    JUNGLE_FENCE_GATE = std::make_shared<Block>(&settings);
    OAK_FENCE_GATE = std::make_shared<Block>(&settings);
    SPRUCE_FENCE_GATE = std::make_shared<Block>(&settings);
    SPRUCE_LOG = std::make_shared<Block>(&settings);
    BIRCH_LOG = std::make_shared<Block>(&settings);
    JUNGLE_LOG = std::make_shared<Block>(&settings);
    DARK_OAK_LOG = std::make_shared<Block>(&settings);
    MELON = std::make_shared<Block>(&settings);
    PUMPKIN = std::make_shared<Block>(&settings);
    SWEET_BERRY_BUSH = std::make_shared<Block>(&settings);
    SANDSTONE_STAIRS = std::make_shared<Block>(&settings);
    SANDSTONE_SLAB = std::make_shared<Block>(&settings);
}

void Blocks::initialize(const std::filesystem::path& blockstatesDirectory) {
    std::error_code error;
    if (!std::filesystem::is_directory(blockstatesDirectory, error)) {
        throw std::runtime_error("Blockstates directory not found: " + blockstatesDirectory.string());
    }

    std::vector<std::string> names;
    for (std::filesystem::directory_iterator entry(blockstatesDirectory, error), end;
         !error && entry != end; entry.increment(error)) {
        if (!entry->is_regular_file(error) || entry->path().extension() != ".json") continue;
        const std::string name = entry->path().stem().string();
        if (name == "block" || name == "item_frame") continue;
        names.push_back(name);
    }
    std::sort(names.begin(), names.end());
    names.erase(std::unique(names.begin(), names.end()), names.end());

    constexpr std::size_t maxRawId = 4095;
    if (names.size() > maxRawId + 1 - registry().size()) {
        throw std::runtime_error("Block registry exceeds the 12-bit block ID range");
    }

    for (const std::string& name : names) {
        const std::string resourceName = "minecraft:" + name;
        if (containsName(resourceName)) continue;
        const auto rawId = static_cast<std::uint16_t>(registry().size());
        // Physical attributes come from the block class + material traits
        // (block::traitsFor) — the analogue of Java's block registration.
        const block::BlockTraits traits = block::traitsFor(resourceName);
        registry().registerObject(resourceName,
            {static_cast<BlockId>(rawId), resourceName, traits.opaqueCube, traits.fluid,
             traits.naturalStone, traits.naturalDirt, traits.slipperiness});
    }
}

std::vector<BlockDefinition> Blocks::all() {
    std::vector<BlockDefinition> out;
    out.reserve(registry().size());
    for (const auto& entry : registry().entries()) out.push_back(entry.value);
    return out;
}

BlockId Blocks::registerVariant(const std::string& name, bool solid, bool fluid) {
    const std::string resourceName = name.find(':') == std::string::npos ? "minecraft:" + name : name;
    // Variants share the base block's name, so they use the first-wins
    // variant registration (like Java where states live inside one block).
    const auto rawId = static_cast<BlockId>(registry().size());
    registry().registerVariantObject(resourceName,
        {rawId, resourceName, solid, fluid, false, false, 0.6f});
    return rawId;
}

namespace {

std::mutex g_stateMutex;
// "name|k=v;k=v" -> variant id
std::unordered_map<std::string, BlockId> g_stateIds;
// variant id -> canonical state key ("" entries omitted)
std::unordered_map<std::uint16_t, std::string> g_stateKeys;

} // namespace

BlockId Blocks::stateId(const std::string& name,
                        const std::unordered_map<std::string, std::string>& props) {
    const std::string resourceName =
        name.find(':') == std::string::npos ? "minecraft:" + name : name;
    if (!contains(resourceName)) return BlockId::AIR;
    const block::BlockClass* cls = block::blockClassFor(resourceName);
    const std::string key = cls ? cls->stateKey(props) : std::string{};
    if (key.empty()) return fromName(resourceName).id;

    const std::string cacheKey = resourceName + "|" + key;
    // Registering a variant appends to the shared block registry, so the
    // whole lookup+register+emplace must stay under one lock: chunk gen
    // workers run stateId concurrently.
    std::lock_guard<std::mutex> lock(g_stateMutex);
    if (auto it = g_stateIds.find(cacheKey); it != g_stateIds.end())
        return it->second;
    const BlockDefinition& base = fromName(resourceName);
    const BlockId id = registerVariant(resourceName, base.solid, base.fluid);
    auto [it, inserted] = g_stateIds.emplace(cacheKey, id);
    if (!inserted) return it->second;
    g_stateKeys[static_cast<std::uint16_t>(id)] = key;
    return id;
}

std::string Blocks::stateKeyOf(BlockId id) {
    std::lock_guard<std::mutex> lock(g_stateMutex);
    const auto it = g_stateKeys.find(static_cast<std::uint16_t>(id));
    return it == g_stateKeys.end() ? std::string{} : it->second;
}

bool Blocks::isDoorOpen(std::uint16_t id) {
    const auto& def = fromRawId(id);
    if (def.name.size() < 5 ||
        def.name.compare(def.name.size() - 5, 5, "_door") != 0)
        return false;
    return stateKeyOf(static_cast<BlockId>(id)).find("open=true") !=
           std::string::npos;
}

namespace {

using Shape = std::array<float, 6>;

std::unordered_map<std::string, std::string> shapeProps(const std::string& key) {
    std::unordered_map<std::string, std::string> props;
    std::size_t pos = 0;
    while (pos < key.size()) {
        const auto semi = key.find(';', pos);
        const auto eq = key.find('=', pos);
        if (eq == std::string::npos) break;
        props.emplace(key.substr(pos, eq - pos),
                      key.substr(eq + 1,
                          semi == std::string::npos ? std::string::npos : semi - eq - 1));
        if (semi == std::string::npos) break;
        pos = semi + 1;
    }
    return props;
}

bool propTrue(const std::unordered_map<std::string, std::string>& p,
              const char* name) {
    const auto it = p.find(name);
    return it != p.end() && it->second == "true";
}

std::string propOf(const std::unordered_map<std::string, std::string>& p,
                   const char* name) {
    const auto it = p.find(name);
    return it == p.end() ? std::string{} : it->second;
}

void stairShapes(std::vector<Shape>& out,
                 const std::unordered_map<std::string, std::string>& p) {
    // Java StairBlock: bottom slab + upper step on the facing half;
    // top half mirrors vertically. shape=inner/outer approximated as
    // straight (same as most engines without corner stair collision).
    const std::string facing = propOf(p, "facing");
    const bool top = propOf(p, "half") == "top";
    const float y0 = top ? 0.5f : 0.0f, y1 = top ? 1.0f : 0.5f;
    const float sy0 = top ? 0.0f : 0.5f, sy1 = top ? 0.5f : 1.0f;
    out.push_back({0.0f, y0, 0.0f, 1.0f, y1, 1.0f});
    if (facing == "north")      out.push_back({0.0f, sy0, 0.0f, 1.0f, sy1, 0.5f});
    else if (facing == "south") out.push_back({0.0f, sy0, 0.5f, 1.0f, sy1, 1.0f});
    else if (facing == "east")  out.push_back({0.5f, sy0, 0.0f, 1.0f, sy1, 1.0f});
    else                        out.push_back({0.0f, sy0, 0.0f, 0.5f, sy1, 1.0f});
}

void fenceLikeShapes(std::vector<Shape>& out,
                     const std::unordered_map<std::string, std::string>& p,
                     float postLo, float postHi, float height) {
    // Java FenceBlock/IronBarsBlock: centre post plus an arm to each
    // connected side. Fence post is 4px wide and 1.5 blocks tall; bars
    // use thin edge bars instead of wide arms.
    const bool bars = postLo > 0.4f;
    out.push_back({postLo, 0.0f, postLo, postHi, height, postHi});
    const float arm = bars ? 0.1875f : 0.5f;
    if (propTrue(p, "north"))
        out.push_back(bars ? Shape{0.0f, 0.0f, 0.0f, 1.0f, height, arm}
                           : Shape{0.0f, 0.0f, 0.0f, 1.0f, height, 0.5f});
    if (propTrue(p, "south"))
        out.push_back(bars ? Shape{0.0f, 0.0f, 1.0f - arm, 1.0f, height, 1.0f}
                           : Shape{0.0f, 0.0f, 0.5f, 1.0f, height, 1.0f});
    if (propTrue(p, "east"))
        out.push_back(bars ? Shape{1.0f - arm, 0.0f, 0.0f, 1.0f, height, 1.0f}
                           : Shape{0.5f, 0.0f, 0.0f, 1.0f, height, 1.0f});
    if (propTrue(p, "west"))
        out.push_back(bars ? Shape{0.0f, 0.0f, 0.0f, arm, height, 1.0f}
                           : Shape{0.0f, 0.0f, 0.0f, 0.5f, height, 1.0f});
}

} // namespace

const std::vector<std::array<float, 6>>& Blocks::collisionShapes(std::uint16_t id) {
    static std::mutex mutex;
    static std::unordered_map<std::uint16_t, std::vector<Shape>> cache;
    static const std::vector<Shape> kEmpty;
    static const std::vector<Shape> kFull = {{{0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f}}};

    {
        std::lock_guard<std::mutex> lock(mutex);
        const auto it = cache.find(id);
        if (it != cache.end()) return it->second;
    }

    const auto& def = fromRawId(id);
    std::vector<Shape> shapes;
    const std::string shortName =
        def.name.substr(def.name.find(':') + 1);
    const bool airFamily = def.name == "minecraft:air" ||
                           def.name == "minecraft:cave_air" ||
                           def.name == "minecraft:void_air";

    if (!airFamily && !def.fluid) {
        const std::string stateKey =
            stateKeyOf(static_cast<BlockId>(id));
        const auto props = stateKey.empty()
            ? std::unordered_map<std::string, std::string>{}
            : shapeProps(stateKey);
        const bool isDoor = shortName == "door" ||
            (shortName.size() >= 5 &&
             shortName.compare(shortName.size() - 5, 5, "_door") == 0);
        const bool openDoor = isDoor && propOf(props, "open") == "true";

        if (openDoor) {
            // no collision
        } else if (isDoor) {
            // Java DoorBlock: thin panel at the edge the door faces.
            const float t = 0.1875f;
            const std::string f = propOf(props, "facing");
            if (f == "north")      shapes.push_back({0, 0, 0, 1, 1, t});
            else if (f == "south") shapes.push_back({0, 0, 1 - t, 1, 1, 1});
            else if (f == "east")  shapes.push_back({1 - t, 0, 0, 1, 1, 1});
            else if (f == "west")  shapes.push_back({0, 0, 0, t, 1, 1});
            else                   shapes.push_back({0, 0, 0.4f, 1, 1, 0.6f});
        } else if (def.name == "minecraft:iron_bars") {
            fenceLikeShapes(shapes, props, 0.4375f, 0.5625f, 1.0f);
        } else if (shortName.size() >= 6 &&
                   shortName.compare(shortName.size() - 6, 6, "_fence") == 0) {
            fenceLikeShapes(shapes, props, 0.375f, 0.625f, 1.5f);
        } else if (shortName.size() >= 7 &&
                   shortName.compare(shortName.size() - 7, 7, "_stairs") == 0) {
            stairShapes(shapes, props);
        } else if (shortName.size() >= 5 &&
                   shortName.compare(shortName.size() - 5, 5, "_slab") == 0) {
            const std::string type = propOf(props, "type");
            if (type == "top")      shapes.push_back({0, 0.5f, 0, 1, 1, 1});
            else if (type == "double") shapes.push_back({0, 0, 0, 1, 1, 1});
            else                    shapes.push_back({0, 0, 0, 1, 0.5f, 1});
        } else if (def.name == "minecraft:end_portal_frame") {
            // Java: 13/16-tall slab plus the eye cube when filled.
            shapes.push_back({0, 0, 0, 1, 0.8125f, 1});
            if (propOf(props, "eye") == "true")
                shapes.push_back({0.25f, 0.8125f, 0.25f, 0.75f, 1, 0.75f});
        } else if (def.solid) {
            shapes.push_back({0, 0, 0, 1, 1, 1});
        }
    }

    std::lock_guard<std::mutex> lock(mutex);
    auto [it, inserted] = cache.emplace(id, std::move(shapes));
    if (!inserted) return it->second;
    return it->second.empty() ? kEmpty : it->second;
}

std::size_t Blocks::count() {
    return registry().size();
}

bool Blocks::contains(const std::string& name) {
    const std::string resourceName = name.find(':') == std::string::npos ? "minecraft:" + name : name;
    return registry().contains(resourceName);
}

BlockId Blocks::getId(const std::string& name) {
    return fromName(name).id;
}

const BlockDefinition& Blocks::get(BlockId id) {
    static const BlockDefinition kFallback{BlockId::AIR, "minecraft:air", false, false, false, false};
    if (const BlockDefinition* def = registry().value(static_cast<int>(id))) return *def;
    return kFallback;
}

const BlockDefinition& Blocks::fromRawId(std::uint16_t id) {
    return get(static_cast<BlockId>(id));
}

const BlockDefinition& Blocks::fromName(const std::string& name) {
    const std::string resourceName = name.find(':') == std::string::npos ? "minecraft:" + name : name;
    static const BlockDefinition kFallback{BlockId::AIR, "minecraft:air", false, false, false, false};
    if (const BlockDefinition* def = registry().value(resourceName)) return *def;
    return kFallback;
}

bool Blocks::isPlacementReplaceable(std::uint16_t id) {
    if (id == 0) return true;
    const BlockDefinition& def = fromRawId(id);
    if (def.fluid) return true;
    // Java Material.isReplaceable(): every air variant is replaceable.
    return def.name == "minecraft:air" || def.name == "minecraft:cave_air" ||
           def.name == "minecraft:void_air";
}

std::string Blocks::getName(BlockId id) {
    return get(id).name;
}

float Blocks::getHardness(BlockId id) {
    // Attribute lookups delegate to the Block instance — the analogue of
    // Java's block.getHardness() reading AbstractBlock.Settings.
    return Block::forName(get(id).name)->getHardness();
}

bool Blocks::isOpaque(BlockId id) { return get(id).solid; }
bool Blocks::isNaturalStone(BlockId id) {
    return Block::forName(get(id).name)->isNaturalStone();
}
bool Blocks::isNaturalDirt(BlockId id) {
    return Block::forName(get(id).name)->isNaturalDirt();
}

}