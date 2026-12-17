#include "block/Blocks.h"
#include "block/Block.h"
#include "block/BlockClass.h"
#include "block/JigsawBlock.h"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <mutex>
#include <stdexcept>
#include <system_error>
#include <unordered_map>
#include <unordered_set>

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
// Function-local static: namespace-scope tables can be read before their
// dynamic initializer runs when another TU's static initializer calls
// Blocks::stateId() first (e.g. VanillaFeatures' config objects), which
// would leave the registry permanently missing every seed block.
const std::vector<BlockDefinition>& seedDefinitions() {
    static const std::vector<BlockDefinition> defs = {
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
    {BlockId::DRAGON_EGG, "minecraft:dragon_egg", true, false, false, false},
    {BlockId::CRIMSON_NYLIUM, "minecraft:crimson_nylium", true, false, false, true},
    {BlockId::WARPED_NYLIUM, "minecraft:warped_nylium", true, false, false, true},
    {BlockId::SOUL_SOIL, "minecraft:soul_soil", true, false, false, true},
    {BlockId::BASALT, "minecraft:basalt", true, false, true, false},
    {BlockId::BLACKSTONE, "minecraft:blackstone", true, false, true, false},
    {BlockId::CRIMSON_STEM, "minecraft:crimson_stem", true, false, false, false},
    {BlockId::WARPED_STEM, "minecraft:warped_stem", true, false, false, false},
    {BlockId::NETHER_WART_BLOCK, "minecraft:nether_wart_block", true, false, false, false},
    {BlockId::WARPED_WART_BLOCK, "minecraft:warped_wart_block", true, false, false, false},
    {BlockId::SHROOMLIGHT, "minecraft:shroomlight", true, false, false, false},
    {BlockId::RESPAWN_ANCHOR, "minecraft:respawn_anchor", true, false, true, false},
    // Java SoulFireBlock: Material.FIRE settings — noCollision,
    // breakInstantly, luminance 10 (LightEngine table), non-solid.
    {BlockId::SOUL_FIRE, "minecraft:soul_fire", false, false, false, false}
    };
    return defs;
}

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
        for (const BlockDefinition& def : seedDefinitions())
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
    const block::BlockClass* cls = block::blockClassFor(resourceName);
    const std::string key = cls ? cls->stateKey(props) : std::string{};

    const std::string cacheKey = resourceName + "|" + key;
    // Registering a variant appends to the shared block registry, so the
    // whole lookup+register+emplace must stay under one lock: chunk gen
    // workers run stateId concurrently.
    std::lock_guard<std::mutex> lock(g_stateMutex);

    if (!contains(resourceName)) {
        // Names missing from the base registry (carpets and any other Java
        // block the enum doesn't cover) must not become air — that silently
        // removes collision and desyncs the client from the server (seen as
        // anticheat rubber-banding on carpeted floors). Register a runtime
        // variant instead; traitsFor resolves class + material properties
        // for any name (carpet -> DecorBlock -> non-solid, and
        // collisionShapes gives it the Java 1px CarpetBlock shape).
        if (registry().size() > 4095) return BlockId::AIR;
        const block::BlockTraits traits = block::traitsFor(resourceName);
        registerVariant(resourceName, traits.opaqueCube, traits.fluid);
        // Fall through: contains() is now true. Stateless names resolve to
        // this variant via fromName(); stateful ones get per-key variants.
    }

    if (key.empty()) return fromName(resourceName).id;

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

std::vector<std::uint16_t> Blocks::allStateIds() {
    std::vector<std::uint16_t> out;
    std::unordered_set<std::uint16_t> seen;
    std::unordered_set<std::string> seenNames;
    // Java iterates Registry.BLOCK in registration order; our registry is
    // sorted by resource name, which is a stable equivalent ordering.
    for (const auto& entry : registry().entries()) {
        const std::string& name = entry.value.name;
        if (!seenNames.insert(name).second) continue; // variant dupes
        const block::BlockClass* cls = block::blockClassFor(name);
        const auto& props = cls->properties();
        if (props.empty()) {
            const std::uint16_t id =
                static_cast<std::uint16_t>(stateId(name, {}));
            if (id != 0 && seen.insert(id).second) out.push_back(id);
            continue;
        }
        // Cartesian product over every declared property domain — Java's
        // StateManager holds exactly these combinations.
        std::vector<block::Properties> combos(1);
        for (const auto& [pname, values] : props) {
            std::vector<block::Properties> next;
            next.reserve(combos.size() * values.size());
            for (const auto& combo : combos)
                for (const auto& v : values) {
                    block::Properties p = combo;
                    p.emplace(pname, v);
                    next.push_back(std::move(p));
                }
            combos = std::move(next);
        }
        for (const auto& combo : combos) {
            const std::uint16_t id =
                static_cast<std::uint16_t>(stateId(name, combo));
            if (id != 0 && seen.insert(id).second) out.push_back(id);
        }
    }
    return out;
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

bool nameEndsWith(const std::string& name, const char* suffix) {
    const std::size_t n = std::char_traits<char>::length(suffix);
    return name.size() >= n && name.compare(name.size() - n, n, suffix) == 0;
}

void stairShapes(std::vector<Shape>& out,
                 const std::unordered_map<std::string, std::string>& p) {
    // Java StairsBlock.getOutlineShape: TOP_SHAPES/BOTTOM_SHAPES indexed by
    // SHAPE_INDICES[shapeIndex], where shapeIndex = SHAPE.ordinal()*4 +
    // FACING.getHorizontal() (south=0, west=1, east=3, north=2). Each entry
    // is the base half-slab plus up to four 8px corner cubes (bit0=NW,
    // bit1=NE, bit2=SW, bit3=SE). Straight stairs reduce to the old
    // slab+half-step; inner/outer stairs get their real corner geometry —
    // approximating them as straight desyncs collision on stair-heavy
    // floors (e.g. BedWars arenas).
    static const int kShapeIndices[20] = {
        12, 5, 3, 10, 14, 13, 7, 11, 13, 7, 11, 14, 8, 4, 1, 2, 4, 1, 2, 8};
    const std::string shape = propOf(p, "shape");
    const int shapeOrdinal =
        shape == "inner_left"  ? 1 :
        shape == "inner_right" ? 2 :
        shape == "outer_left"  ? 3 :
        shape == "outer_right" ? 4 : 0;
    const std::string facing = propOf(p, "facing");
    const int facingHorizontal =
        facing == "south" ? 0 : facing == "west" ? 1 :
        facing == "east"  ? 3 : 2; // north (Java default)
    const int i = kShapeIndices[shapeOrdinal * 4 + facingHorizontal];
    const bool top = propOf(p, "half") == "top";
    // Base: bottom slab for half=bottom, top slab for half=top.
    out.push_back(top ? Shape{0.0f, 0.5f, 0.0f, 1.0f, 1.0f, 1.0f}
                     : Shape{0.0f, 0.0f, 0.0f, 1.0f, 0.5f, 1.0f});
    // Corner cubes sit on the opposite half: bottom stairs get top-half
    // (y 0.5-1) corners, top stairs get bottom-half (y 0-0.5) corners.
    const float cy0 = top ? 0.0f : 0.5f, cy1 = top ? 0.5f : 1.0f;
    static const float kCorners[4][4] = {
        {0.0f, 0.0f, 0.5f, 0.5f},   // bit0: north-west  x0-.5 z0-.5
        {0.5f, 0.0f, 1.0f, 0.5f},   // bit1: north-east  x.5-1 z0-.5
        {0.0f, 0.5f, 0.5f, 1.0f},   // bit2: south-west  x0-.5 z.5-1
        {0.5f, 0.5f, 1.0f, 1.0f},   // bit3: south-east  x.5-1 z.5-1
    };
    for (int bit = 0; bit < 4; ++bit) {
        if (i & (1 << bit)) {
            const auto& c = kCorners[bit];
            out.push_back({c[0], cy0, c[1], c[2], cy1, c[3]});
        }
    }
}

// Java HorizontalConnectingBlock.createShapes(radius1, radius2, height, 0,
// height) in pixels: a centre post (8±r1 wide) plus, for each connected
// side, an arm (8±r2 wide, reaching 8+r2 px toward the edge, full height).
// Used by FenceBlock (2,2,24px), WallBlock (0,3,24px) and PaneBlock /
// IronBars (1,1,16px).
void connectingShapes(std::vector<Shape>& out,
                      const std::unordered_map<std::string, std::string>& p,
                      float postHalfPx, float armHalfPx, float heightPx) {
    const float f = (8.0f - postHalfPx) * (1.0f / 16.0f);
    const float g = (8.0f + postHalfPx) * (1.0f / 16.0f);
    const float h = (8.0f - armHalfPx) * (1.0f / 16.0f);
    const float i = (8.0f + armHalfPx) * (1.0f / 16.0f);
    const float height = heightPx * (1.0f / 16.0f);
    if (g > f) out.push_back({f, 0.0f, f, g, height, g});
    if (propTrue(p, "north")) out.push_back({h, 0.0f, 0.0f, i, height, i});
    if (propTrue(p, "south")) out.push_back({h, 0.0f, h, i, height, 1.0f});
    if (propTrue(p, "west"))  out.push_back({0.0f, 0.0f, h, i, height, i});
    if (propTrue(p, "east"))  out.push_back({h, 0.0f, h, 1.0f, height, i});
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
        } else if (shortName == "cobweb") {
            // Java CobwebBlock doesn't override the outline: Block's
            // default is a full cube and it IS collidable — cobwebs block
            // movement in vanilla.
            shapes.push_back({0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f});
        } else if (nameEndsWith(shortName, "_trapdoor")) {
            // Java TrapdoorBlock: closed = 3px horizontal panel (top/bottom
            // by half), open = 3px vertical panel at the facing edge.
            const float t = 3.0f / 16.0f;
            if (propOf(props, "open") == "true") {
                const std::string f = propOf(props, "facing");
                if (f == "south")      shapes.push_back({0.0f, 0.0f, 0.0f, 1.0f, 1.0f, t});
                else if (f == "west")  shapes.push_back({1.0f - t, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f});
                else if (f == "east")  shapes.push_back({0.0f, 0.0f, 0.0f, t, 1.0f, 1.0f});
                else                   shapes.push_back({0.0f, 0.0f, 1.0f - t, 1.0f, 1.0f, 1.0f});
            } else if (propOf(props, "half") == "top") {
                shapes.push_back({0.0f, 1.0f - t, 0.0f, 1.0f, 1.0f, 1.0f});
            } else {
                shapes.push_back({0.0f, 0.0f, 0.0f, 1.0f, t, 1.0f});
            }
        } else if (nameEndsWith(shortName, "_fence_gate")) {
            // Java FenceGateBlock: open = no collision; closed = 4px panel
            // spanning the block on the axis perpendicular to facing.
            if (propOf(props, "open") != "true") {
                const float t0 = 6.0f / 16.0f, t1 = 10.0f / 16.0f;
                const std::string f = propOf(props, "facing");
                if (f == "east" || f == "west")
                    shapes.push_back({t0, 0.0f, 0.0f, t1, 1.0f, 1.0f});
                else
                    shapes.push_back({0.0f, 0.0f, t0, 1.0f, 1.0f, t1});
            }
        } else if (shortName == "snow") {
            // Java SnowBlock: collision = LAYERS_TO_SHAPE[layers - 1], i.e.
            // (layers-1)*2 px tall — replicate exactly.
            const int layers = std::clamp(
                std::atoi(propOf(props, "layers").c_str()), 1, 8);
            const float h = (layers - 1) * 2.0f / 16.0f;
            if (h > 0.0f) shapes.push_back({0.0f, 0.0f, 0.0f, 1.0f, h, 1.0f});
        } else if (nameEndsWith(shortName, "_carpet")) {
            // Java CarpetBlock.SHAPE = 1px slab.
            shapes.push_back({0.0f, 0.0f, 0.0f, 1.0f, 1.0f / 16.0f, 1.0f});
        } else if (nameEndsWith(shortName, "_pressure_plate")) {
            // Java AbstractPressurePlateBlock: 1px plate, 0.5px pressed.
            if (propOf(props, "powered") == "true")
                shapes.push_back({1.0f / 16.0f, 0.0f, 1.0f / 16.0f,
                                  15.0f / 16.0f, 0.5f / 16.0f, 15.0f / 16.0f});
            else
                shapes.push_back({1.0f / 16.0f, 0.0f, 1.0f / 16.0f,
                                  15.0f / 16.0f, 1.0f / 16.0f, 15.0f / 16.0f});
        } else if (shortName == "iron_bars" ||
                   nameEndsWith(shortName, "_pane")) {
            // Java PaneBlock (glass panes, iron bars, stained glass panes):
            // HorizontalConnectingBlock(1, 1, 16, 16, 16).
            connectingShapes(shapes, props, 1.0f, 1.0f, 16.0f);
        } else if (nameEndsWith(shortName, "_fence")) {
            // Java FenceBlock: HorizontalConnectingBlock(2, 2, 16, 16, 24).
            connectingShapes(shapes, props, 2.0f, 2.0f, 24.0f);
        } else if (nameEndsWith(shortName, "_wall")) {
            // Java WallBlock: HorizontalConnectingBlock(0, 3, 0, 14, 24) —
            // degenerate (zero-width) post, 6px arms to 11px, 1.5 tall.
            connectingShapes(shapes, props, 0.0f, 3.0f, 24.0f);
        } else if (shortName.size() >= 7 &&
                   shortName.compare(shortName.size() - 7, 7, "_stairs") == 0) {
            stairShapes(shapes, props);
        } else if (shortName.size() >= 5 &&
                   shortName.compare(shortName.size() - 5, 5, "_slab") == 0) {
            const std::string type = propOf(props, "type");
            if (type == "top")      shapes.push_back({0, 0.5f, 0, 1, 1, 1});
            else if (type == "double") shapes.push_back({0, 0, 0, 1, 1, 1});
            else                    shapes.push_back({0, 0, 0, 1, 0.5f, 1});
        } else if (nameEndsWith(shortName, "_bed")) {
            // Java BedBlock outline: a 3-9px mattress slab plus two 3px
            // legs on the half's outer corners.
            const float top = 3.0f / 16.0f;
            const float bottom = 9.0f / 16.0f;
            const float leg = 3.0f / 16.0f;
            const float inset = 13.0f / 16.0f;
            const std::string facing = propOf(props, "facing");
            const bool foot = propOf(props, "part") != "head";
            // `a` runs foot->head along the facing axis; `b` is the width.
            // For each half the legs sit on the outer (non-shared) end.
            const float a0 = foot ? 0.0f : inset;
            const float a1 = foot ? leg : 1.0f;
            shapes.push_back({0.0f, top, 0.0f, 1.0f, bottom, 1.0f});
            for (const float b : {0.0f, inset}) {
                if (facing == "north" || facing == "south") {
                    const float z0 = facing == "south" ? a0 : 1.0f - a1;
                    const float z1 = facing == "south" ? a1 : 1.0f - a0;
                    shapes.push_back({b, 0.0f, z0, b + leg, leg, z1});
                } else {
                    const float x0 = facing == "east" ? a0 : 1.0f - a1;
                    const float x1 = facing == "east" ? a1 : 1.0f - a0;
                    shapes.push_back({x0, 0.0f, b, x1, leg, b + leg});
                }
            }
        } else if (def.name == "minecraft:end_portal_frame") {
            // Java: 13/16-tall slab plus the eye cube when filled.
            shapes.push_back({0, 0, 0, 1, 0.8125f, 1});
            if (propOf(props, "eye") == "true")
                shapes.push_back({0.25f, 0.8125f, 0.25f, 0.75f, 1, 0.75f});
        } else if (shortName == "end_rod") {
            // Java EndRodBlock: axis Y = 4px column box(6,0,6,10,16,10);
            // axis X/Z = 16-long 4px bars centred on the other two axes.
            const float lo = 6.0f / 16.0f, hi = 10.0f / 16.0f;
            const std::string facing = propOf(props, "facing");
            if (facing == "east" || facing == "west")
                shapes.push_back({0.0f, lo, lo, 1.0f, hi, hi});
            else if (facing == "north" || facing == "south")
                shapes.push_back({lo, lo, 0.0f, hi, hi, 1.0f});
            else
                shapes.push_back({lo, 0.0f, lo, hi, 1.0f, hi});
        } else if (shortName == "grass_path" || shortName == "dirt_path" ||
                   shortName == "farmland") {
            // Java GrassPathBlock/FarmlandBlock.SHAPE = 15/16-tall slab;
            // collision defaults to the outline shape in Java.
            shapes.push_back({0.0f, 0.0f, 0.0f, 1.0f, 15.0f / 16.0f, 1.0f});
        } else if (shortName == "soul_sand") {
            // Java SoulSandBlock.COLLISION_SHAPE = 14/16 tall. Its outline
            // shape stays a full cube (soul sand renders full height).
            shapes.push_back({0.0f, 0.0f, 0.0f, 1.0f, 14.0f / 16.0f, 1.0f});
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
    // Java SnowBlock.canReplace: only a single snow layer is replaceable by
    // a different item (stacking more snow is item-specific).
    if (def.name == "minecraft:snow") {
        const std::string key = stateKeyOf(static_cast<BlockId>(id));
        const auto pos = key.find("layers=");
        if (pos == std::string::npos) return true;
        return std::atoi(key.c_str() + pos + 7) <= 1;
    }
    return materialIsReplaceable(def.name);
}

std::string Blocks::getName(BlockId id) {
    return get(id).name;
}

float Blocks::getHardness(BlockId id) {
    // Attribute lookups delegate to the Block instance — the analogue of
    // Java's block.getHardness() reading AbstractBlock.Settings.
    return Block::forName(get(id).name)->getHardness();
}

namespace {

// Java AbstractBlock.Settings.strength(hardness[, resistance]): the
// single-argument form sets blast resistance == hardness, so the fallback
// delegates to getHardness. This table covers the notable two-argument
// registrations from Blocks.java plus fluids (100) and unbreakables
// (3600000) that a hardness fallback cannot express.
float blastResistanceOverride(const std::string& name) {
    static const std::unordered_set<std::string> kUnbreakable = {
        "minecraft:bedrock", "minecraft:barrier", "minecraft:end_portal",
        "minecraft:end_portal_frame", "minecraft:command_block",
        "minecraft:chain_command_block", "minecraft:repeating_command_block",
        "minecraft:structure_block", "minecraft:jigsaw",
    };
    if (kUnbreakable.count(name)) return 3600000.0f;
    if (name == "minecraft:obsidian" || name == "minecraft:crying_obsidian" ||
        name == "minecraft:anvil" || name == "minecraft:chipped_anvil" ||
        name == "minecraft:damaged_anvil") return 1200.0f;
    if (name == "minecraft:ender_chest") return 600.0f;
    if (name == "minecraft:end_stone") return 9.0f;
    static const std::unordered_set<std::string> kResistant6 = {
        "minecraft:stone", "minecraft:granite", "minecraft:polished_granite",
        "minecraft:diorite", "minecraft:polished_diorite",
        "minecraft:andesite", "minecraft:polished_andesite",
        "minecraft:cobblestone", "minecraft:mossy_cobblestone",
        "minecraft:stone_bricks", "minecraft:mossy_stone_bricks",
        "minecraft:cracked_stone_bricks", "minecraft:chiseled_stone_bricks",
        "minecraft:bricks", "minecraft:nether_bricks",
        "minecraft:purpur_block", "minecraft:prismarine",
        "minecraft:prismarine_bricks", "minecraft:dark_prismarine",
        "minecraft:coal_block", "minecraft:iron_block",
        "minecraft:gold_block", "minecraft:diamond_block",
        "minecraft:emerald_block", "minecraft:lapis_block",
    };
    if (kResistant6.count(name)) return 6.0f;
    return -1.0f;
}

} // namespace

float Blocks::getBlastResistance(std::uint16_t rawId) {
    const BlockDefinition& def = fromRawId(rawId);
    // Java Fluid.getBlastResistance: water and lava both report 100.
    if (def.fluid) return 100.0f;
    const float override = blastResistanceOverride(def.name);
    if (override >= 0.0f) return override;
    return std::max(0.0f,
                    getHardness(static_cast<BlockId>(rawId)));
}

bool Blocks::isOpaque(BlockId id) { return get(id).solid; }
bool Blocks::isNaturalStone(BlockId id) {
    return Block::forName(get(id).name)->isNaturalStone();
}
bool Blocks::isNaturalDirt(BlockId id) {
    return Block::forName(get(id).name)->isNaturalDirt();
}

}