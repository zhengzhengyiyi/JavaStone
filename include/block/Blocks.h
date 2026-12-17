#pragma once

#include <array>
#include <cstdint>
#include <cstddef>
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include "util/Registry.h"

namespace block {

enum class BlockId : std::uint16_t {
    AIR = 0,
    BEDROCK = 1,
    STONE = 2,
    DIRT = 3,
    GRASS_BLOCK = 4,
    WATER = 5,
    GRANITE = 6,
    DIORITE = 7,
    ANDESITE = 8,
    COARSE_DIRT = 9,
    PODZOL = 10,
    SAND = 11,
    GRAVEL = 12,
    RED_SAND = 13,
    SANDSTONE = 14,
    SNOW_BLOCK = 15,
    MYCELIUM = 16,
    ICE = 17,
    CLAY = 18,
    COBBLESTONE = 19,
    MOSSY_COBBLESTONE = 20,
    OAK_PLANKS = 21,
    OAK_LOG = 22,
    STRIPPED_OAK_LOG = 23,
    OAK_STAIRS = 24,
    GLASS_PANE = 25,
    WHITE_TERRACOTTA = 26,
    COBWEB = 27,
    STRUCTURE_BLOCK = 28,
    JIGSAW = 29,
    STRUCTURE_VOID = 30,
    TORCH = 31,
    WALL_TORCH = 32,
    GRASS_PATH = 33,
    OAK_FENCE = 34,
    SPRUCE_FENCE = 35,
    BIRCH_FENCE = 36,
    JUNGLE_FENCE = 37,
    ACACIA_FENCE = 38,
    DARK_OAK_FENCE = 39,
    NETHER_BRICK_FENCE = 40,
    LADDER = 41,
    IRON_BARS = 42,
    NETHER_BRICKS = 43,
    PURPUR_BLOCK = 44,
    END_STONE_BRICKS = 45,
    WHEAT = 46,
    CARROTS = 47,
    POTATOES = 48,
    BEETROOTS = 49,
    DOOR = 50,
    BRICKS = 51,
    CHEST = 52,
    DISPENSER = 53,
    SMOOTH_SANDSTONE = 54,
    CUT_SANDSTONE = 55,
    TERRACOTTA = 56,
    SMOOTH_SANDSTONE_STAIRS = 57,
    SMOOTH_SANDSTONE_SLAB = 58,
    MELON_STEM = 59,
    ACACIA_PLANKS = 60,
    ACACIA_STAIRS = 61,
    ACACIA_LOG = 62,
    ACACIA_WOOD = 63,
    ORANGE_TERRACOTTA = 64,
    YELLOW_TERRACOTTA = 65,
    RED_TERRACOTTA = 66,
    SPRUCE_PLANKS = 67,
    SPRUCE_SLAB = 68,
    STRIPPED_SPRUCE_LOG = 69,
    STRIPPED_SPRUCE_WOOD = 70,
    BROWN_STAINED_GLASS_PANE = 71,
    LANTERN = 72,
    PUMPKIN_STEM = 73,
    SMOOTH_SANDSTONE_WALL = 74,
    SANDSTONE_WALL = 75,
    CAMPFIRE = 76,
    PINE = 77,
    ACACIA_FENCE_GATE = 78,
    BIRCH_FENCE_GATE = 79,
    DARK_OAK_FENCE_GATE = 80,
    JUNGLE_FENCE_GATE = 81,
    OAK_FENCE_GATE = 82,
    SPRUCE_FENCE_GATE = 83,
    SPRUCE_LOG = 84,
    BIRCH_LOG = 85,
    JUNGLE_LOG = 86,
    DARK_OAK_LOG = 87,
    MELON = 88,
    PUMPKIN = 89,
    SWEET_BERRY_BUSH = 90,
    SANDSTONE_STAIRS = 91,
    SANDSTONE_SLAB = 92,
    OBSIDIAN = 93,
    LAVA = 94,
    FIRE = 95,
    NETHER_PORTAL = 96,
    NETHERRACK = 97,
    SOUL_SAND = 98,
    GLOWSTONE = 99,
    NETHER_QUARTZ_ORE = 100,
    END_PORTAL = 101,
    END_PORTAL_FRAME = 102,
    END_STONE = 103,
    STONE_BRICKS = 104,
    MOSSY_STONE_BRICKS = 105,
    CRACKED_STONE_BRICKS = 106,
    CHISELED_STONE_BRICKS = 107,
    NETHER_BRICK_STAIRS = 108,
    DRAGON_EGG = 109,
    CRIMSON_NYLIUM = 110,
    WARPED_NYLIUM = 111,
    SOUL_SOIL = 112,
    BASALT = 113,
    BLACKSTONE = 114,
    CRIMSON_STEM = 115,
    WARPED_STEM = 116,
    NETHER_WART_BLOCK = 117,
    WARPED_WART_BLOCK = 118,
    SHROOMLIGHT = 119,
    RESPAWN_ANCHOR = 120,
    SOUL_FIRE = 121
};

struct BlockDefinition {
    BlockId id;
    std::string name;
    bool solid;
    bool fluid;
    bool naturalStone;
    bool naturalDirt;
    float slipperiness = 0.6f;
};

class Blocks {
public:
    static std::shared_ptr<class Block> AIR;
    static std::shared_ptr<class Block> BEDROCK;
    static std::shared_ptr<class Block> STONE;
    static std::shared_ptr<class Block> DIRT;
    static std::shared_ptr<class Block> GRASS_BLOCK;
    static std::shared_ptr<class Block> WATER;
    static std::shared_ptr<class Block> GRANITE;
    static std::shared_ptr<class Block> DIORITE;
    static std::shared_ptr<class Block> ANDESITE;
    static std::shared_ptr<class Block> COARSE_DIRT;
    static std::shared_ptr<class Block> PODZOL;
    static std::shared_ptr<class Block> SAND;
    static std::shared_ptr<class Block> GRAVEL;
    static std::shared_ptr<class Block> RED_SAND;
    static std::shared_ptr<class Block> SANDSTONE;
    static std::shared_ptr<class Block> SNOW_BLOCK;
    static std::shared_ptr<class Block> MYCELIUM;
    static std::shared_ptr<class Block> ICE;
    static std::shared_ptr<class Block> CLAY;
    static std::shared_ptr<class Block> COBBLESTONE;
    static std::shared_ptr<class Block> MOSSY_COBBLESTONE;
    static std::shared_ptr<class Block> OAK_PLANKS;
    static std::shared_ptr<class Block> OAK_LOG;
    static std::shared_ptr<class Block> STRIPPED_OAK_LOG;
    static std::shared_ptr<class Block> OAK_STAIRS;
    static std::shared_ptr<class Block> GLASS_PANE;
    static std::shared_ptr<class Block> WHITE_TERRACOTTA;
    static std::shared_ptr<class Block> COBWEB;
    static std::shared_ptr<class Block> STRUCTURE_BLOCK;
    static std::shared_ptr<class Block> JIGSAW;
    static std::shared_ptr<class Block> STRUCTURE_VOID;
    static std::shared_ptr<class Block> TORCH;
    static std::shared_ptr<class Block> WALL_TORCH;
    static std::shared_ptr<class Block> GRASS_PATH;
    static std::shared_ptr<class Block> OAK_FENCE;
    static std::shared_ptr<class Block> SPRUCE_FENCE;
    static std::shared_ptr<class Block> BIRCH_FENCE;
    static std::shared_ptr<class Block> JUNGLE_FENCE;
    static std::shared_ptr<class Block> ACACIA_FENCE;
    static std::shared_ptr<class Block> DARK_OAK_FENCE;
    static std::shared_ptr<class Block> NETHER_BRICK_FENCE;
    static std::shared_ptr<class Block> LADDER;
    static std::shared_ptr<class Block> IRON_BARS;
    static std::shared_ptr<class Block> NETHER_BRICKS;
    static std::shared_ptr<class Block> PURPUR_BLOCK;
    static std::shared_ptr<class Block> END_STONE_BRICKS;
    static std::shared_ptr<class Block> WHEAT;
    static std::shared_ptr<class Block> CARROTS;
    static std::shared_ptr<class Block> POTATOES;
    static std::shared_ptr<class Block> BEETROOTS;
    static std::shared_ptr<class Block> DOOR;
    static std::shared_ptr<class Block> BRICKS;
    static std::shared_ptr<class Block> CHEST;
    static std::shared_ptr<class Block> DISPENSER;
    static std::shared_ptr<class Block> SMOOTH_SANDSTONE;
    static std::shared_ptr<class Block> CUT_SANDSTONE;
    static std::shared_ptr<class Block> TERRACOTTA;
    static std::shared_ptr<class Block> SMOOTH_SANDSTONE_STAIRS;
    static std::shared_ptr<class Block> SMOOTH_SANDSTONE_SLAB;
    static std::shared_ptr<class Block> MELON_STEM;
    static std::shared_ptr<class Block> ACACIA_PLANKS;
    static std::shared_ptr<class Block> ACACIA_STAIRS;
    static std::shared_ptr<class Block> ACACIA_LOG;
    static std::shared_ptr<class Block> ACACIA_WOOD;
    static std::shared_ptr<class Block> ORANGE_TERRACOTTA;
    static std::shared_ptr<class Block> YELLOW_TERRACOTTA;
    static std::shared_ptr<class Block> RED_TERRACOTTA;
    static std::shared_ptr<class Block> SPRUCE_PLANKS;
    static std::shared_ptr<class Block> SPRUCE_SLAB;
    static std::shared_ptr<class Block> STRIPPED_SPRUCE_LOG;
    static std::shared_ptr<class Block> STRIPPED_SPRUCE_WOOD;
    static std::shared_ptr<class Block> BROWN_STAINED_GLASS_PANE;
    static std::shared_ptr<class Block> LANTERN;
    static std::shared_ptr<class Block> PUMPKIN_STEM;
    static std::shared_ptr<class Block> SMOOTH_SANDSTONE_WALL;
    static std::shared_ptr<class Block> SANDSTONE_WALL;
    static std::shared_ptr<class Block> CAMPFIRE;
    static std::shared_ptr<class Block> PINE;
    static std::shared_ptr<class Block> ACACIA_FENCE_GATE;
    static std::shared_ptr<class Block> BIRCH_FENCE_GATE;
    static std::shared_ptr<class Block> DARK_OAK_FENCE_GATE;
    static std::shared_ptr<class Block> JUNGLE_FENCE_GATE;
    static std::shared_ptr<class Block> OAK_FENCE_GATE;
    static std::shared_ptr<class Block> SPRUCE_FENCE_GATE;
    static std::shared_ptr<class Block> SPRUCE_LOG;
    static std::shared_ptr<class Block> BIRCH_LOG;
    static std::shared_ptr<class Block> JUNGLE_LOG;
    static std::shared_ptr<class Block> DARK_OAK_LOG;
    static std::shared_ptr<class Block> MELON;
    static std::shared_ptr<class Block> PUMPKIN;
    static std::shared_ptr<class Block> SWEET_BERRY_BUSH;
    static std::shared_ptr<class Block> SANDSTONE_STAIRS;
    static std::shared_ptr<class Block> SANDSTONE_SLAB;

    // The block registry — Java's Registries.BLOCK. Seeded with the fixed
    // BlockId table, then extended by initialize() (asset blockstates) and
    // registerVariant()/stateId() (runtime state variants).
    static util::Registry<BlockDefinition>& registry();
    // Loads every blockstate asset as a runtime block definition. The first 19
    // IDs stay fixed for world-generation compatibility; remaining names are
    // assigned in sorted resource-name order.
    static void initialize(const std::filesystem::path& blockstatesDirectory);
    static void initializeBlocks();
    static std::vector<BlockDefinition> all();
    // Registers an additional runtime block-state variant (e.g. water flow
    // levels). The variant shares `name` with its base block so name-based
    // lookups (models, collision, translucency) treat it identically; only
    // the raw id differs. Returns the new BlockId.
    static BlockId registerVariant(const std::string& name, bool solid, bool fluid);
    // Returns the block id for a block + state property set (Java-style
    // block states). Single-state blocks and empty property sets return
    // the base block id. Stateful results are registered as runtime
    // variants sharing the base block's name/flags.
    static BlockId stateId(const std::string& name,
                           const std::unordered_map<std::string, std::string>& props);
    // Canonical state key ("k=v;k=v") for a state-variant id, "" for
    // base blocks / unknown ids.
    static std::string stateKeyOf(BlockId id);
    // Java DebugChunkGenerator.BLOCK_STATES: every block state id,
    // flattened in registry order. Stateful blocks contribute their full
    // property-domain cartesian product (materialized via stateId());
    // stateless blocks contribute their base id. Ids are deduplicated
    // and AIR is excluded. Bounded by the 12-bit id range.
    static std::vector<std::uint16_t> allStateIds();
    // True for door state variants whose open property is true; open
    // doors have no collision shape (Java DoorBlock.getOutlineShape).
    static bool isDoorOpen(std::uint16_t id);
    // Collision sub-boxes in unit block space {x0,y0,z0,x1,y1,z1}, mirroring
    // Java's OutlineShape/VoxelShape: stairs, slabs, fences, bars, doors and
    // end portal frames get partial shapes; other solids return one full
    // cube; air family, fluids, plants, open doors etc. return empty.
    static const std::vector<std::array<float, 6>>& collisionShapes(std::uint16_t id);
    static std::size_t count();
    static bool contains(const std::string& name);
    static BlockId getId(const std::string& name);
    static const BlockDefinition& get(BlockId id);
    static const BlockDefinition& fromRawId(std::uint16_t id);
    static const BlockDefinition& fromName(const std::string& name);
    // Java BlockState.isReplaceable()/canReplace(): air variants and
    // fluids can be overwritten by block placement.
    static bool isPlacementReplaceable(std::uint16_t id);
    static std::string getName(BlockId id);
    static float getHardness(BlockId id);
    // Java Block.getBlastResistance(): the second strength() argument.
    // Drives Explosion's per-ray power drain (obsidian 1200, unbreakables
    // 3600000, fluids 100, everything else ~= its hardness).
    static float getBlastResistance(std::uint16_t rawId);
    static bool isOpaque(BlockId id);
    static bool isNaturalStone(BlockId id);
    static bool isNaturalDirt(BlockId id);
};

}