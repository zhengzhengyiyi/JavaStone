#include "inventory/ItemRegistry.h"

#include "item/Item.h"
#include "item/ToolData.h"
#include "render/BlockModelResolver.h"
#include "util/text/JsonValue.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace inventory {
namespace {

std::string displayNameFor(const std::string& identifier) {
    std::string name = identifier.substr(identifier.find(':') + 1);
    bool capitalize = true;
    for (char& c : name) {
        if (c == '_') {
            c = ' ';
            capitalize = true;
        } else if (capitalize) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            capitalize = false;
        }
    }
    return name;
}

// Placeable block item: the item name doubles as the block name, resolved
// through the block registry (Blocks::fromName) at query time.
ItemDefinition blockItem(int id, const char* name, const char* tab) {
    const std::string identifier = std::string("minecraft:") + name;
    return {id, identifier, displayNameFor(identifier), identifier, "", 64, tab};
}

// Item without a placeable block; itemTexture is a flat icon.
ItemDefinition flatItem(int id, const char* name, const char* texture, const char* tab,
                        int maxCount = 64) {
    const std::string identifier = std::string("minecraft:") + name;
    return {id, identifier, displayNameFor(identifier), std::nullopt,
            std::string("minecraft/textures/item/") + texture + ".png", maxCount, tab};
}

const std::vector<ItemDefinition> ITEMS = {
    // Existing ids 1-16 are kept stable.
    blockItem(1,  "dirt",          "nature"),
    blockItem(2,  "stone",         "building"),
    blockItem(3,  "oak_log",       "nature"),
    flatItem(4,   "diamond_pickaxe",      "diamond_pickaxe", "tools"),
    blockItem(5,  "grass_block",   "nature"),
    blockItem(6,  "sand",          "nature"),
    blockItem(7,  "cobblestone",   "building"),
    blockItem(8,  "oak_planks",    "building"),
    blockItem(9,  "bricks",        "building"),
    blockItem(10, "nether_bricks", "building"),
    blockItem(11, "sandstone",     "building"),
    blockItem(12, "gravel",        "nature"),
    blockItem(13, "granite",       "nature"),
    blockItem(14, "diorite",       "nature"),
    blockItem(15, "andesite",      "nature"),
    blockItem(16, "terracotta",    "building"),

    // ---- Building blocks ----
    blockItem(17, "bedrock",        "building"),
    blockItem(18, "mossy_cobblestone", "building"),
    blockItem(19, "cobweb",         "building"),
    blockItem(20, "coarse_dirt",    "nature"),
    blockItem(21, "podzol",         "nature"),
    blockItem(22, "mycelium",       "nature"),
    blockItem(23, "clay",           "nature"),
    blockItem(24, "ice",            "nature"),
    blockItem(25, "snow_block",     "nature"),
    blockItem(26, "red_sand",       "nature"),
    blockItem(27, "spruce_planks",  "building"),
    blockItem(28, "birch_planks",   "building"),
    blockItem(29, "jungle_planks",  "building"),
    blockItem(30, "acacia_planks",  "building"),
    blockItem(31, "dark_oak_planks","building"),
    blockItem(32, "spruce_log",     "nature"),
    blockItem(33, "birch_log",      "nature"),
    blockItem(34, "jungle_log",     "nature"),
    blockItem(35, "dark_oak_log",   "nature"),
    blockItem(36, "acacia_log",     "nature"),
    blockItem(37, "stripped_oak_log",    "nature"),
    blockItem(38, "stripped_spruce_log", "nature"),
    blockItem(39, "white_terracotta",   "building"),
    blockItem(40, "orange_terracotta",  "building"),
    blockItem(41, "yellow_terracotta",  "building"),
    blockItem(42, "red_terracotta",     "building"),
    blockItem(43, "cut_sandstone",      "building"),
    blockItem(44, "purpur_block",       "building"),
    blockItem(45, "end_stone_bricks",   "building"),
    blockItem(46, "glass",          "building"),
    blockItem(47, "glass_pane",     "building"),
    blockItem(48, "oak_door",       "building"),
    blockItem(49, "lantern",        "building"),
    blockItem(50, "torch",          "building"),
    blockItem(51, "grass_path",     "nature"),
    blockItem(52, "stone_bricks",         "building"),
    blockItem(53, "mossy_stone_bricks",   "building"),
    blockItem(54, "chiseled_stone_bricks", "building"),
    blockItem(55, "smooth_stone",         "building"),
    blockItem(56, "bookshelf",            "building"),

    // ---- Nature (ores, stones, storage - Java's building_blocks tab) ----
    blockItem(57, "oak_leaves",      "decorations"),
    blockItem(58, "spruce_leaves",   "decorations"),
    blockItem(59, "birch_leaves",    "decorations"),
    blockItem(60, "jungle_leaves",   "decorations"),
    blockItem(61, "acacia_leaves",   "decorations"),
    blockItem(62, "dark_oak_leaves", "decorations"),
    blockItem(63, "coal_ore",        "nature"),
    blockItem(64, "iron_ore",        "nature"),
    blockItem(65, "gold_ore",        "nature"),
    blockItem(66, "diamond_ore",     "nature"),
    blockItem(67, "redstone_ore",    "nature"),
    blockItem(68, "lapis_ore",       "nature"),
    blockItem(69, "emerald_ore",     "nature"),
    blockItem(70, "glowstone",       "nature"),
    blockItem(71, "iron_block",      "nature"),
    blockItem(72, "gold_block",      "nature"),
    blockItem(73, "diamond_block",   "nature"),
    blockItem(74, "emerald_block",   "nature"),
    blockItem(75, "lapis_block",     "nature"),
    blockItem(76, "redstone_block",  "nature"),
    blockItem(77, "obsidian",        "nature"),
    blockItem(78, "netherrack",      "nature"),
    blockItem(79, "soul_sand",       "nature"),
    blockItem(80, "slime_block",     "nature"),
    blockItem(81, "sponge",          "nature"),
    blockItem(82, "wet_sponge",      "nature"),
    blockItem(83, "dragon_egg",      "nature"),
    blockItem(84, "melon",           "nature"),
    blockItem(85, "pumpkin",         "nature"),
    blockItem(86, "melon_stem",      "decorations"),
    blockItem(87, "pumpkin_stem",    "decorations"),
    blockItem(88, "sweet_berry_bush","decorations"),

    // ---- Redstone ----
    blockItem(89, "dispenser",    "redstone"),
    blockItem(90, "redstone_lamp","redstone"),
    blockItem(91, "redstone_torch","redstone"),
    blockItem(92, "lever",        "redstone"),
    blockItem(93, "dropper",      "redstone"),
    blockItem(94, "jukebox",      "redstone"),
    blockItem(95, "note_block",   "redstone"),
    blockItem(96, "beacon",       "redstone"),
    blockItem(97, "anvil",        "redstone"),
    blockItem(98, "tnt",          "redstone"),
    blockItem(99, "tripwire_hook","redstone"),
    blockItem(100, "daylight_detector","redstone"),
    blockItem(101, "comparator",  "redstone"),
    blockItem(102, "repeater",    "redstone"),
    flatItem(103, "redstone",     "redstone", "redstone"),

    // ---- Food ----
    blockItem(104, "wheat",        "food"),
    blockItem(105, "carrots",      "food"),
    blockItem(106, "potatoes",     "food"),
    blockItem(107, "beetroots",    "food"),
    flatItem(108, "apple",                "apple",           "food"),
    flatItem(109, "bread",                "bread",           "food"),
    flatItem(110, "cooked_beef",          "cooked_beef",     "food"),
    flatItem(111, "porkchop",             "porkchop",        "food"),
    flatItem(112, "cooked_porkchop",      "cooked_porkchop", "food"),
    flatItem(113, "chicken",              "chicken",         "food"),
    flatItem(114, "cooked_chicken",       "cooked_chicken",  "food"),
    flatItem(115, "mutton",               "mutton",          "food"),
    flatItem(116, "cooked_mutton",        "cooked_mutton",   "food"),
    flatItem(117, "rabbit",               "rabbit",          "food"),
    flatItem(118, "cooked_rabbit",        "cooked_rabbit",   "food"),
    flatItem(119, "beef",                 "beef",            "food"),
    flatItem(120, "beetroot",             "beetroot",        "food"),
    flatItem(121, "beetroot_soup",        "beetroot_soup",   "food"),
    flatItem(122, "carrot",               "carrot",          "food"),
    flatItem(123, "golden_carrot",        "golden_carrot",   "food"),
    flatItem(124, "potato",               "potato",          "food"),
    flatItem(125, "baked_potato",         "baked_potato",    "food"),
    flatItem(126, "poisonous_potato",     "poisonous_potato","food"),
    flatItem(127, "melon_slice",          "melon_slice",     "food"),
    flatItem(128, "sweet_berries",        "sweet_berries",   "food"),
    flatItem(129, "cookie",               "cookie",          "food"),
    flatItem(130, "cake",                 "cake",            "food"),
    flatItem(131, "pumpkin_pie",          "pumpkin_pie",     "food"),
    flatItem(132, "mushroom_stew",        "mushroom_stew",   "food"),
    flatItem(133, "rabbit_stew",          "rabbit_stew",     "food"),
    flatItem(134, "suspicious_stew",      "suspicious_stew", "food"),
    flatItem(135, "golden_apple",         "golden_apple",    "food"),
    flatItem(136, "chorus_fruit",         "chorus_fruit",    "food"),
    flatItem(137, "popped_chorus_fruit",  "popped_chorus_fruit", "food"),
    flatItem(138, "dried_kelp",           "dried_kelp",      "food"),
    flatItem(139, "kelp",                 "kelp",            "food"),
    flatItem(140, "egg",                  "egg",             "food"),
    flatItem(141, "rotten_flesh",         "rotten_flesh",    "food"),
    flatItem(142, "pufferfish",           "pufferfish",      "food"),
    flatItem(143, "tropical_fish",        "tropical_fish",   "food"),
    flatItem(144, "cod",                  "cod",             "food"),
    flatItem(145, "salmon",               "salmon",          "food"),
    flatItem(146, "cod_bucket",           "cod_bucket",      "food", 1),
    flatItem(147, "salmon_bucket",        "salmon_bucket",   "food", 1),
    flatItem(148, "pufferfish_bucket",    "pufferfish_bucket","food", 1),
    flatItem(149, "tropical_fish_bucket", "tropical_fish_bucket", "food", 1),

    // ---- Tools ----
    flatItem(150, "wooden_pickaxe",   "wooden_pickaxe",   "tools"),
    flatItem(151, "stone_pickaxe",    "stone_pickaxe",    "tools"),
    flatItem(152, "iron_pickaxe",     "iron_pickaxe",     "tools"),
    flatItem(153, "golden_pickaxe",   "golden_pickaxe",   "tools"),
    flatItem(154, "wooden_axe",       "wooden_axe",       "tools"),
    flatItem(155, "stone_axe",        "stone_axe",        "tools"),
    flatItem(156, "iron_axe",         "iron_axe",         "tools"),
    flatItem(157, "golden_axe",       "golden_axe",       "tools"),
    flatItem(158, "diamond_axe",      "diamond_axe",      "tools"),
    flatItem(159, "wooden_shovel",    "wooden_shovel",    "tools"),
    flatItem(160, "stone_shovel",     "stone_shovel",     "tools"),
    flatItem(161, "iron_shovel",      "iron_shovel",      "tools"),
    flatItem(162, "golden_shovel",    "golden_shovel",    "tools"),
    flatItem(163, "diamond_shovel",   "diamond_shovel",   "tools"),
    flatItem(164, "wooden_hoe",       "wooden_hoe",       "tools"),
    flatItem(165, "stone_hoe",        "stone_hoe",        "tools"),
    flatItem(166, "iron_hoe",         "iron_hoe",         "tools"),
    flatItem(167, "golden_hoe",       "golden_hoe",       "tools"),
    flatItem(168, "diamond_hoe",      "diamond_hoe",      "tools"),
    flatItem(169, "shears",           "shears",           "tools"),
    flatItem(170, "compass",          "compass_00",       "tools"),
    flatItem(171, "clock",            "clock_00",         "tools"),

    // ---- Combat ----
    flatItem(172, "wooden_sword",     "wooden_sword",     "combat"),
    flatItem(173, "stone_sword",      "stone_sword",      "combat"),
    flatItem(174, "iron_sword",       "iron_sword",       "combat"),
    flatItem(175, "golden_sword",     "golden_sword",     "combat"),
    flatItem(176, "diamond_sword",    "diamond_sword",    "combat"),
    flatItem(178, "bow",              "bow",              "combat"),
    flatItem(179, "trident",          "trident",          "combat"),
    flatItem(180, "leather_helmet",   "leather_helmet",   "combat"),
    flatItem(181, "leather_chestplate","leather_chestplate","combat"),
    flatItem(182, "leather_leggings", "leather_leggings", "combat"),
    flatItem(183, "leather_boots",    "leather_boots",    "combat"),
    flatItem(184, "chainmail_helmet", "chainmail_helmet", "combat"),
    flatItem(185, "chainmail_chestplate","chainmail_chestplate","combat"),
    flatItem(186, "chainmail_leggings","chainmail_leggings","combat"),
    flatItem(187, "chainmail_boots",  "chainmail_boots",  "combat"),
    flatItem(188, "iron_helmet",      "iron_helmet",      "combat"),
    flatItem(189, "iron_chestplate",  "iron_chestplate",  "combat"),
    flatItem(190, "iron_leggings",    "iron_leggings",    "combat"),
    flatItem(191, "iron_boots",       "iron_boots",       "combat"),
    flatItem(192, "golden_helmet",    "golden_helmet",    "combat"),
    flatItem(193, "golden_chestplate","golden_chestplate","combat"),
    flatItem(194, "golden_leggings",  "golden_leggings",  "combat"),
    flatItem(195, "golden_boots",     "golden_boots",     "combat"),
    flatItem(196, "diamond_helmet",   "diamond_helmet",   "combat"),
    flatItem(197, "diamond_chestplate","diamond_chestplate","combat"),
    flatItem(198, "diamond_leggings", "diamond_leggings", "combat"),
    flatItem(199, "diamond_boots",    "diamond_boots",    "combat"),
    flatItem(200, "turtle_helmet",    "turtle_helmet",    "combat"),
    flatItem(201, "leather_horse_armor","leather_horse_armor","combat"),
    flatItem(202, "iron_horse_armor", "iron_horse_armor", "combat"),
    flatItem(203, "golden_horse_armor","golden_horse_armor","combat"),
    flatItem(204, "diamond_horse_armor","diamond_horse_armor","combat"),
    flatItem(205, "elytra",           "elytra",           "combat"),
    flatItem(206, "arrow",            "arrow",            "combat"),
    flatItem(207, "spectral_arrow",   "spectral_arrow",   "combat"),

    // ---- Misc / materials ----
    flatItem(208, "stick",             "stick",            "misc"),
    flatItem(209, "bone",              "bone",             "misc"),
    flatItem(210, "bone_meal",         "bone_meal",        "misc"),
    flatItem(211, "string",            "string",           "misc"),
    flatItem(212, "feather",           "feather",          "misc"),
    flatItem(213, "leather",           "leather",          "misc"),
    flatItem(214, "ink_sac",           "ink_sac",          "misc"),
    flatItem(215, "paper",             "paper",             "misc"),
    flatItem(216, "book",              "book",             "misc"),
    flatItem(217, "writable_book",     "writable_book",    "misc"),
    // Java: WrittenBookItem/WrittenBook have no ItemGroup — they appear
    // only in the creative search tab, not Misc.
    flatItem(218, "written_book",      "written_book",     ""),
    flatItem(219, "enchanted_book",    "enchanted_book",   ""),
    flatItem(220, "flint",             "flint",            "misc"),
    flatItem(221, "flint_and_steel",   "flint_and_steel",  "misc"),
    flatItem(222, "name_tag",          "name_tag",         "misc"),
    flatItem(223, "lead",              "lead",             "misc"),
    flatItem(224, "saddle",            "saddle",           "misc"),
    flatItem(225, "ender_pearl",       "ender_pearl",      "misc"),
    flatItem(226, "phantom_membrane",  "phantom_membrane", "misc"),
    flatItem(227, "ender_eye",         "ender_eye",        "misc"),
    flatItem(228, "blaze_rod",         "blaze_rod",        "misc"),
    flatItem(229, "nether_star",       "nether_star",      "misc"),
    flatItem(230, "rabbit_foot",       "rabbit_foot",      "misc"),
    flatItem(231, "rabbit_hide",       "rabbit_hide",      "misc"),
    flatItem(232, "slime_ball",        "slime_ball",       "misc"),
    flatItem(233, "prismarine_shard",  "prismarine_shard", "misc"),
    flatItem(234, "prismarine_crystals","prismarine_crystals","misc"),
    flatItem(235, "quartz",            "quartz",           "misc"),
    flatItem(236, "clay_ball",         "clay_ball",        "misc"),
    flatItem(237, "brick",             "brick",            "misc"),
    flatItem(238, "nether_brick",      "nether_brick",     "misc"),
    flatItem(239, "coal",              "coal",             "misc"),
    flatItem(240, "charcoal",          "charcoal",         "misc"),
    flatItem(241, "iron_ingot",        "iron_ingot",       "misc"),
    flatItem(242, "iron_nugget",       "iron_nugget",      "misc"),
    flatItem(243, "gold_ingot",        "gold_ingot",       "misc"),
    flatItem(244, "gold_nugget",       "gold_nugget",      "misc"),
    flatItem(245, "diamond",           "diamond",          "misc"),
    flatItem(246, "emerald",           "emerald",          "misc"),
    flatItem(247, "lapis_lazuli",      "lapis_lazuli",     "misc"),
    flatItem(248, "black_dye",         "black_dye",        "misc"),
    flatItem(249, "red_dye",           "red_dye",          "misc"),
    flatItem(250, "green_dye",         "green_dye",        "misc"),
    flatItem(251, "brown_dye",         "brown_dye",        "misc"),
    flatItem(252, "blue_dye",          "blue_dye",         "misc"),
    flatItem(253, "purple_dye",        "purple_dye",       "misc"),
    flatItem(254, "cyan_dye",          "cyan_dye",         "misc"),
    flatItem(255, "light_gray_dye",    "light_gray_dye",   "misc"),
    flatItem(256, "gray_dye",          "gray_dye",         "misc"),
    flatItem(257, "pink_dye",          "pink_dye",         "misc"),
    flatItem(258, "lime_dye",          "lime_dye",         "misc"),
    flatItem(259, "yellow_dye",        "yellow_dye",       "misc"),
    flatItem(260, "light_blue_dye",    "light_blue_dye",   "misc"),
    flatItem(261, "magenta_dye",       "magenta_dye",      "misc"),
    flatItem(262, "orange_dye",        "orange_dye",       "misc"),
    flatItem(263, "white_dye",         "white_dye",        "misc"),
    flatItem(264, "totem_of_undying",  "totem_of_undying", "misc"),
    flatItem(265, "firework_rocket",   "firework_rocket",  "misc"),
    flatItem(266, "firework_star",     "firework_star",    "misc"),
    flatItem(267, "music_disc_11",     "music_disc_11",    "misc"),
    flatItem(268, "music_disc_13",     "music_disc_13",    "misc"),
    flatItem(269, "music_disc_blocks", "music_disc_blocks","misc"),
    flatItem(270, "music_disc_cat",    "music_disc_cat",   "misc"),
    flatItem(271, "music_disc_chirp",  "music_disc_chirp", "misc"),
    flatItem(272, "music_disc_far",    "music_disc_far",   "misc"),
    flatItem(273, "music_disc_mall",   "music_disc_mall",  "misc"),
    flatItem(274, "music_disc_mellohi","music_disc_mellohi","misc"),
    flatItem(275, "music_disc_stal",   "music_disc_stal",  "misc"),
    flatItem(276, "music_disc_strad",  "music_disc_strad", "misc"),
    flatItem(277, "music_disc_ward",   "music_disc_ward",  "misc"),
    flatItem(278, "lava_bucket",       "lava_bucket",      "misc", 1),
    flatItem(279, "water_bucket",      "water_bucket",     "brewing", 16),
    flatItem(280, "milk_bucket",       "milk_bucket",      "brewing", 16),
    flatItem(281, "bowl",              "bowl",             "misc", 16),
    flatItem(350, "bucket",            "bucket",           "misc", 16),

    // ---- Transportation ----
    flatItem(282, "oak_boat",          "oak_boat",         "transport"),
    flatItem(283, "spruce_boat",       "spruce_boat",      "transport"),
    flatItem(284, "birch_boat",        "birch_boat",       "transport"),
    flatItem(285, "jungle_boat",       "jungle_boat",      "transport"),
    flatItem(286, "acacia_boat",       "acacia_boat",      "transport"),
    flatItem(287, "dark_oak_boat",     "dark_oak_boat",    "transport"),
    flatItem(288, "minecart",          "minecart",         "transport"),
    flatItem(289, "chest_minecart",    "chest_minecart",   "transport"),
    flatItem(290, "furnace_minecart",  "furnace_minecart", "transport"),
    flatItem(291, "tnt_minecart",      "tnt_minecart",     "transport"),
    flatItem(292, "hopper_minecart",   "hopper_minecart",  "transport"),
    flatItem(293, "command_block_minecart","command_block_minecart","transport"),

    // ---- Brewing ----
    flatItem(294, "blaze_powder",      "blaze_powder",     "brewing"),
    flatItem(295, "ghast_tear",        "ghast_tear",       "brewing"),
    flatItem(296, "magma_cream",       "magma_cream",      "brewing"),
    flatItem(297, "gunpowder",         "gunpowder",        "brewing"),
    flatItem(298, "glowstone_dust",    "glowstone_dust",   "brewing"),
    flatItem(299, "sugar",             "sugar",            "brewing"),
    flatItem(300, "spider_eye",        "spider_eye",       "brewing"),
    flatItem(301, "fermented_spider_eye", "fermented_spider_eye", "brewing"),
    flatItem(302, "experience_bottle", "experience_bottle","brewing"),
    flatItem(303, "wheat_seeds",       "wheat_seeds",      "food"),
    flatItem(304, "beetroot_seeds",    "beetroot_seeds",   "food"),
    flatItem(305, "melon_seeds",       "melon_seeds",      "food"),
    flatItem(306, "pumpkin_seeds",     "pumpkin_seeds",    "food"),
    flatItem(307, "cocoa_beans",       "cocoa_beans",      "food"),

    // ---- Remaining misc ----
    flatItem(308, "armor_stand",       "armor_stand",      "misc"),

    // ---- New placeable blocks (resolved via the block registry) ----
    blockItem(309, "barrel",             "building"),
    blockItem(310, "furnace",            "building"),
    blockItem(311, "smoker",             "building"),
    blockItem(312, "blast_furnace",      "building"),
    blockItem(313, "crafting_table",     "building"),
    blockItem(314, "enchanting_table",   "building"),
    blockItem(315, "brewing_stand",      "brewing"),
    blockItem(316, "hopper",             "redstone"),
    blockItem(317, "cartography_table",  "building"),
    blockItem(318, "fletching_table",    "building"),
    blockItem(319, "loom",               "building"),
    blockItem(320, "stonecutter",        "building"),
    blockItem(321, "grindstone",         "building"),
    blockItem(322, "composter",          "building"),
    blockItem(323, "cauldron",           "building"),
    blockItem(324, "end_portal_frame",   "building"),
    blockItem(325, "bell",               "building"),
    blockItem(326, "rail",               "transport"),
    blockItem(327, "powered_rail",       "transport"),
    blockItem(328, "activator_rail",     "transport"),
    blockItem(329, "detector_rail",      "transport"),

    // ---- Decorations: flowers ----
    blockItem(330, "dandelion",          "decorations"),
    blockItem(331, "poppy",              "decorations"),
    blockItem(332, "blue_orchid",        "decorations"),
    blockItem(333, "allium",             "decorations"),
    blockItem(334, "azure_bluet",        "decorations"),
    blockItem(335, "red_tulip",          "decorations"),
    blockItem(336, "orange_tulip",       "decorations"),
    blockItem(337, "white_tulip",        "decorations"),
    blockItem(338, "pink_tulip",         "decorations"),
    blockItem(339, "oxeye_daisy",        "decorations"),
    blockItem(340, "cornflower",         "decorations"),
    blockItem(341, "lily_of_the_valley", "decorations"),
    blockItem(342, "sunflower",          "decorations"),
    blockItem(343, "peony",              "decorations"),
    blockItem(344, "wither_rose",        "decorations"),

    // ---- Brewing: potions & bottles ----
    flatItem(345, "potion",              "potion",           "brewing"),
    flatItem(346, "splash_potion",       "splash_potion",    "brewing"),
    flatItem(347, "lingering_potion",    "lingering_potion", "brewing"),
    flatItem(348, "glass_bottle",        "glass_bottle",     "brewing", 16),
    flatItem(349, "dragon_breath",       "dragon_breath",    "brewing"),
    blockItem(351, "nether_quartz_ore",  "nature"),
};

// NOTE: item ids were renumbered when tabs were reorganized to match Java's
// ItemGroups; ids are not stable across versions (singleplayer only).

const ItemDefinition* findById(int id) {
    return ItemRegistry::registry().value(id);
}

} // namespace

util::Registry<ItemDefinition>& ItemRegistry::registry() {
    static util::Registry<ItemDefinition> reg;
    static std::once_flag once;
    std::call_once(once, [&] {
        for (const ItemDefinition& def : ITEMS)
            reg.registerObject(def.identifier, def, def.id);
    });
    return reg;
}

ItemDefinition& ItemRegistry::registerItem(ItemDefinition def) {
    int rawId = def.id;
    if (rawId <= 0) {
        rawId = 1;
        for (const auto& entry : registry().entries())
            rawId = std::max(rawId, entry.rawId + 1);
    }
    def.id = rawId;
    return registry().registerObject(def.identifier, std::move(def), rawId);
}

std::vector<ItemDefinition> ItemRegistry::all() {
    std::vector<ItemDefinition> out;
    out.reserve(registry().size());
    for (const auto& entry : registry().entries()) out.push_back(entry.value);
    return out;
}

const ItemDefinition* ItemRegistry::byId(int id) { return findById(id); }

const ItemDefinition* ItemRegistry::byIdentifier(std::string_view identifier) {
    std::string needle(identifier);
    constexpr std::string_view prefix = "minecraft:";
    if (needle.rfind(prefix, 0) != 0) needle = std::string(prefix) + needle;
    return registry().value(needle);
}

const ItemDefinition* ItemRegistry::byNameOrId(std::string_view name) {
    if (const ItemDefinition* def = byIdentifier(name)) return def;
    // Numeric fallback so /give 4 still works.
    bool numeric = !name.empty() &&
        std::all_of(name.begin(), name.end(), [](char c) { return std::isdigit(static_cast<unsigned char>(c)); });
    if (numeric) return findById(std::stoi(std::string(name)));
    return nullptr;
}

std::string ItemRegistry::displayNameForId(int id) {
    if (const ItemDefinition* def = findById(id)) return def->displayName;
    return "Item " + std::to_string(id);
}

std::vector<std::string> ItemRegistry::identifiers() {
    std::vector<std::string> result;
    result.reserve(registry().size());
    for (const auto& entry : registry().entries()) result.push_back(entry.identifier);
    return result;
}

std::optional<std::uint16_t> blockIdForItem(int itemId) {
    const ItemDefinition* def = findById(itemId);
    if (!def || !def->block || !block::Blocks::contains(*def->block)) return std::nullopt;
    return static_cast<std::uint16_t>(block::Blocks::getId(*def->block));
}

item::Item* ItemRegistry::itemForId(int itemId) {
    // Lazily instantiate behaviour objects, like Java's Item registry
    // holding Item instances directly.
    static std::unordered_map<int, std::unique_ptr<item::Item>> items;
    static std::mutex itemsMutex;
    {
        std::lock_guard<std::mutex> lock(itemsMutex);
        if (auto it = items.find(itemId); it != items.end()) return it->second.get();
    }
    const ItemDefinition* def = findById(itemId);
    if (!def) return nullptr;
    auto created = item::Item::forDefinition(*def);
    item::Item* raw = created.get();
    {
        std::lock_guard<std::mutex> lock(itemsMutex);
        auto [it, inserted] = items.emplace(itemId, std::move(created));
        if (!inserted) raw = it->second.get();
    }
    return raw;
}

namespace {

std::string blockShortName(block::BlockId id) {
    const std::string name = block::Blocks::getName(id);
    return name.substr(name.find(':') + 1);
}

bool endsWith(const std::string& value, const char* suffix) {
    const std::size_t n = std::strlen(suffix);
    return value.size() >= n && value.compare(value.size() - n, n, suffix) == 0;
}

// Java ItemGroups approximation for items registered from model JSONs:
// the static table above carries hand-tuned tabs, this only classifies
// the auto-registered remainder.
std::string guessCreativeTab(const std::string& name, bool isBlock) {
    if (endsWith(name, "_boat") || name.find("minecart") != std::string::npos ||
        name == "rail" || name == "powered_rail" || name == "activator_rail" ||
        name == "detector_rail") {
        return "transport";
    }
    if (endsWith(name, "_helmet") || endsWith(name, "_chestplate") ||
        endsWith(name, "_leggings") || endsWith(name, "_boots") ||
        endsWith(name, "_horse_armor") || name == "elytra" ||
        name == "tipped_arrow") {
        return "combat";
    }
    if (endsWith(name, "_sword") || name == "bow" || name == "trident" ||
        name == "crossbow" || name == "arrow" || name == "spectral_arrow" ||
        name == "shield") {
        return "combat";
    }
    if (endsWith(name, "_pickaxe") || endsWith(name, "_axe") ||
        endsWith(name, "_shovel") || endsWith(name, "_hoe") ||
        name == "shears" || name == "fishing_rod" ||
        name == "carrot_on_a_stick" || name == "flint_and_steel" ||
        name == "spyglass" || name == "brush") {
        return "tools";
    }
    if (name.find("potion") != std::string::npos || endsWith(name, "_dye") ||
        name == "blaze_powder" || name == "ghast_tear" ||
        name == "magma_cream" || name == "gunpowder" ||
        name == "glowstone_dust" || name == "sugar" || name == "spider_eye" ||
        name == "fermented_spider_eye" || name == "experience_bottle" ||
        name == "glass_bottle" || name == "dragon_breath") {
        return "brewing";
    }
    static const std::unordered_set<std::string> foodNames = {
        "apple", "beef", "beetroot", "beetroot_soup", "bread", "cake",
        "carrot", "chicken", "chorus_fruit", "cooked_beef", "cooked_chicken",
        "cooked_mutton", "cooked_porkchop", "cooked_rabbit", "cookie",
        "dried_kelp", "egg", "enchanted_golden_apple", "golden_apple",
        "golden_carrot", "glistering_melon_slice", "honey_bottle",
        "melon_slice", "mushroom_stew", "mutton", "porkchop", "potato",
        "baked_potato", "poisonous_potato", "pufferfish", "rabbit",
        "rabbit_stew", "rotten_flesh", "salmon", "sweet_berries",
        "tropical_fish", "cod"};
    if (foodNames.count(name)) return "food";
    if (name.find("redstone") != std::string::npos || name == "tnt" ||
        name == "observer" || name == "piston" || name == "sticky_piston" ||
        name == "piston_head" || name == "moving_piston" ||
        name == "hopper" || name == "dropper" || name == "dispenser" ||
        name == "note_block" || name == "jukebox" ||
        name == "daylight_detector" || name.find("shulker") != std::string::npos ||
        endsWith(name, "_pressure_plate") || endsWith(name, "_button")) {
        return "redstone";
    }
    static const std::unordered_set<std::string> decorationNames = {
        "dandelion", "poppy", "blue_orchid", "allium", "azure_bluet",
        "red_tulip", "orange_tulip", "white_tulip", "pink_tulip",
        "oxeye_daisy", "cornflower", "lily_of_the_valley", "sunflower",
        "peony", "wither_rose", "brown_mushroom", "red_mushroom",
        "crimson_fungus", "warped_fungus", "bamboo", "cactus",
        "sugar_cane", "vine", "lily_pad", "kelp", "kelp_plant",
        "seagrass", "tall_seagrass", "flower_pot", "dead_bush",
        "brown_mushroom_block", "red_mushroom_block", "mushroom_stem",
        "nether_wart_block", "wart_block", "hay_block"};
    if (decorationNames.count(name) || endsWith(name, "_sapling") ||
        endsWith(name, "_leaves") || endsWith(name, "_mushroom") ||
        endsWith(name, "_coral") || endsWith(name, "_coral_fan") ||
        endsWith(name, "_coral_block") || endsWith(name, "_carpet") ||
        endsWith(name, "_bed") || endsWith(name, "_banner") ||
        endsWith(name, "_sign")) {
        return "decorations";
    }
    return isBlock ? "building" : "misc";
}

// Registers every item model JSON that has no registry entry yet, so the
// full vanilla item set (banners, beds, wool, ...) is craftable. Block
// items resolve through the block registry like the static blockItem()
// entries; everything else renders from its model JSON via iconForItem().
void registerModelItems(const std::filesystem::path& assetRoot) {
    const auto itemDir = assetRoot / "minecraft" / "models" / "item";
    std::error_code error;
    if (!std::filesystem::is_directory(itemDir, error)) return;

    std::vector<std::string> names;
    for (const auto& entry : std::filesystem::directory_iterator(itemDir, error)) {
        if (!entry.is_regular_file(error) || entry.path().extension() != ".json")
            continue;
        names.push_back(entry.path().stem().string());
    }
    std::sort(names.begin(), names.end());

    for (const std::string& name : names) {
        // Air has an item model for technical reasons but is not an item.
        if (name == "air" || name == "cave_air" || name == "void_air") continue;
        const std::string identifier = "minecraft:" + name;
        if (ItemRegistry::byIdentifier(identifier)) continue;

        const bool isBlock = block::Blocks::contains(identifier);
        static const std::unordered_set<std::string> unstackable = {
            "crossbow", "fishing_rod", "carrot_on_a_stick", "shield",
            "warped_fungus_on_a_stick", "end_crystal", "brush", "spyglass",
            "recovery_compass", "echo_shard"};
        // Java: shulker boxes (all colours) have max stack size 1;
        // shulker_shell is a normal stackable item.
        const bool unstackableItem =
            unstackable.count(name) ||
            (name.size() >= 11 &&
             name.compare(name.size() - 11, 11, "shulker_box") == 0);
        ItemDefinition def;
        def.identifier = identifier;
        def.displayName = displayNameFor(identifier);
        def.block = isBlock ? std::optional<std::string>(identifier) : std::nullopt;
        def.itemTexture = "";
        def.maxCount = unstackableItem ? 1 : 64;
        def.creativeTab = guessCreativeTab(name, isBlock);
        ItemRegistry::registerItem(std::move(def));
    }
}

std::string blockTexture(const std::string& file) {
    return "minecraft/textures/block/" + file + ".png";
}

} // namespace

BlockIconTextures blockIconTextures(block::BlockId id) {
    // Prefer the block model JSON (blockstates -> models/block) like Java's
    // baked block models; the hand-tuned table below is the fallback.
    const render::BlockModelTextures& model =
        render::BlockModelResolver::forBlock(block::Blocks::getName(id));
    if (model.resolved) {
        return {model.faces[0], model.faces[3], model.faces[4]};
    }
    const std::string shortName = blockShortName(id);
    const std::string base = blockTexture(shortName);

    // Blocks whose icon uses dedicated top/side/front textures.
    static const std::unordered_map<std::string, std::array<std::string, 3>> overrides = {
        {"grass_block", {blockTexture("grass_block_top"), blockTexture("grass_block_side"), blockTexture("grass_block_side")}},
        {"oak_log",     {blockTexture("oak_log_top"),     blockTexture("oak_log"),         blockTexture("oak_log")}},
        {"sandstone",   {blockTexture("sandstone_top"),   blockTexture("sandstone"),       blockTexture("sandstone")}},
        {"podzol",      {blockTexture("podzol_top"),      blockTexture("podzol_side"),     blockTexture("podzol_side")}},
        {"mycelium",    {blockTexture("mycelium_top"),    blockTexture("mycelium_side"),   blockTexture("mycelium_side")}},
        {"melon",       {blockTexture("melon_top"),       blockTexture("melon_side"),      blockTexture("melon_side")}},
        {"pumpkin",     {blockTexture("pumpkin_top"),     blockTexture("pumpkin_side"),    blockTexture("pumpkin_side")}},
        {"grass_path",  {blockTexture("grass_path_top"),  blockTexture("grass_path_side"), blockTexture("grass_path_side")}},
        {"carrots",     {blockTexture("carrots_stage3"), blockTexture("carrots_stage3"), blockTexture("carrots_stage3")}},
        {"potatoes",    {blockTexture("potatoes_stage3"),blockTexture("potatoes_stage3"),blockTexture("potatoes_stage3")}},
        {"beetroots",   {blockTexture("beetroots_stage3"),blockTexture("beetroots_stage3"),blockTexture("beetroots_stage3")}},
        {"sweet_berry_bush", {blockTexture("sweet_berry_bush_stage3"), blockTexture("sweet_berry_bush_stage3"), blockTexture("sweet_berry_bush_stage3")}},
        {"snow_block",  {blockTexture("snow"), blockTexture("snow"), blockTexture("snow")}},
        {"glass_pane",  {blockTexture("glass_pane_top"), blockTexture("glass_pane_top"), blockTexture("glass_pane_top")}},
        {"oak_door",    {blockTexture("oak_door_bottom"), blockTexture("oak_door_bottom"), blockTexture("oak_door_bottom")}},
        {"dispenser",   {blockTexture("dispenser_front"), blockTexture("dispenser_front"), blockTexture("dispenser_front")}},
        {"dropper",     {blockTexture("dropper_front"), blockTexture("dropper_front"), blockTexture("dropper_front")}},
        {"jukebox",     {blockTexture("jukebox_side"), blockTexture("jukebox_side"), blockTexture("jukebox_side")}},
        {"tnt",         {blockTexture("tnt_side"), blockTexture("tnt_side"), blockTexture("tnt_side")}},
        {"daylight_detector", {blockTexture("daylight_detector_top"), blockTexture("daylight_detector_top"), blockTexture("daylight_detector_top")}},
        {"comparator",  {blockTexture("comparator_on"), blockTexture("comparator_on"), blockTexture("comparator_on")}},
        {"furnace",     {blockTexture("furnace_front"), blockTexture("furnace_front"), blockTexture("furnace_front")}},
        {"smoker",      {blockTexture("smoker_front"), blockTexture("smoker_front"), blockTexture("smoker_front")}},
        {"blast_furnace", {blockTexture("blast_furnace_front"), blockTexture("blast_furnace_front"), blockTexture("blast_furnace_front")}},
        {"crafting_table", {blockTexture("crafting_table_top"), blockTexture("crafting_table_top"), blockTexture("crafting_table_top")}},
        {"enchanting_table", {blockTexture("enchanting_table_top"), blockTexture("enchanting_table_top"), blockTexture("enchanting_table_top")}},
        {"hopper",      {blockTexture("hopper_outside"), blockTexture("hopper_outside"), blockTexture("hopper_outside")}},
        {"cartography_table", {blockTexture("cartography_table_top"), blockTexture("cartography_table_top"), blockTexture("cartography_table_top")}},
        {"fletching_table", {blockTexture("fletching_table_front"), blockTexture("fletching_table_front"), blockTexture("fletching_table_front")}},
        {"loom",        {blockTexture("loom_front"), blockTexture("loom_front"), blockTexture("loom_front")}},
        {"stonecutter", {blockTexture("stonecutter_top"), blockTexture("stonecutter_top"), blockTexture("stonecutter_top")}},
        {"grindstone",  {blockTexture("grindstone_side"), blockTexture("grindstone_side"), blockTexture("grindstone_side")}},
        {"composter",   {blockTexture("composter_side"), blockTexture("composter_side"), blockTexture("composter_side")}},
        {"cauldron",    {blockTexture("cauldron_side"), blockTexture("cauldron_side"), blockTexture("cauldron_side")}},
        {"barrel",      {blockTexture("barrel_side"), blockTexture("barrel_side"), blockTexture("barrel_side")}},
        {"bell",        {blockTexture("bell_side"), blockTexture("bell_side"), blockTexture("bell_side")}},
        {"end_portal_frame", {blockTexture("end_portal_frame_top"), blockTexture("end_portal_frame_top"), blockTexture("end_portal_frame_top")}},
        {"sunflower",   {blockTexture("sunflower_top"), blockTexture("sunflower_top"), blockTexture("sunflower_top")}},
        {"peony",       {blockTexture("peony_top"), blockTexture("peony_top"), blockTexture("peony_top")}},
    };
    if (shortName == "wheat") {
        const std::string wheat = blockTexture("wheat_stage7");
        return {wheat, wheat, wheat};
    }
    if (const auto it = overrides.find(shortName); it != overrides.end()) {
        return {it->second[0], it->second[1], it->second[2]};
    }
    // Log-type blocks use <name>_top for the top face when present.
    if (shortName.size() > 4 && shortName.substr(shortName.size() - 4) == "_log") {
        return {blockTexture(shortName + "_top"), base, base};
    }
    return {base, base, base};
}

namespace {

std::filesystem::path g_assetRoot;
std::unordered_map<int, ItemIcon> g_iconCache;

} // namespace

void ItemRegistry::initialize(const std::filesystem::path& assetRoot) {
    g_assetRoot = assetRoot;
    g_iconCache.clear();
    render::BlockModelResolver::initialize(assetRoot);
    item::ToolData::initialize(assetRoot);
    registerModelItems(assetRoot);
}

ItemIcon iconForItem(int itemId) {
    const ItemDefinition* def = findById(itemId);
    if (!def) return {};
    if (const auto it = g_iconCache.find(itemId); it != g_iconCache.end()) return it->second;

    ItemIcon icon;
    // Resolve the icon from assets/minecraft/models/item/<name>.json, like
    // Java's ModelLoader: a "block/..." parent bakes to a block cube, while
    // item parents (generated/handheld/templates) use textures.layer0 as a
    // flat sprite.
    if (!g_assetRoot.empty()) {
        const std::string shortName = def->identifier.substr(def->identifier.find(':') + 1);
        const auto jsonPath =
            g_assetRoot / "minecraft" / "models" / "item" / (shortName + ".json");
        std::ifstream in(jsonPath);
        if (in) {
            std::ostringstream contents;
            contents << in.rdbuf();
            try {
                const Texts::JsonValue model = Texts::JsonValue::parse(contents.str());
                const std::string parent =
                    model.contains("parent") && model.at("parent").isString()
                        ? model.at("parent").asString()
                        : "";
                std::string layer0;
                if (model.contains("textures") && model.at("textures").isObject() &&
                    model.at("textures").contains("layer0") &&
                    model.at("textures").at("layer0").isString()) {
                    layer0 = model.at("textures").at("layer0").asString();
                }
                if (parent.rfind("block/", 0) == 0) {
                    if (const auto blockId = blockIdForItem(itemId)) {
                        icon.blockCube = true;
                        icon.block = blockIconTextures(static_cast<block::BlockId>(*blockId));
                        icon.blockModelName = block::Blocks::getName(
                            static_cast<block::BlockId>(*blockId));
                        // Only worth a model icon when the baked model has
                        // real element geometry; cube_all blocks keep the
                        // cheap textured-cube path.
                        if (render::BlockModelResolver::forBlock(
                                icon.blockModelName).elements.empty())
                            icon.blockModelName.clear();
                    } else if (!layer0.empty()) {
                        icon.sprite = "minecraft/textures/" + layer0 + ".png";
                    }
                } else {
                    // Java ModelLoader resolves textures through the parent
                    // chain: template_*/generated parents often carry the
                    // layer0 the child JSON omits (e.g. every spawn egg
                    // inherits item/spawn_egg from template_spawn_egg).
                    std::string ref = parent;
                    for (int depth = 0; layer0.empty() && !ref.empty() && depth < 8;
                         ++depth) {
                        if (ref.rfind("item/", 0) != 0) break;
                        std::ifstream pin(g_assetRoot / "minecraft" / "models" /
                                          (ref.substr(5) + ".json"));
                        if (!pin) break;
                        std::ostringstream pcontents;
                        pcontents << pin.rdbuf();
                        try {
                            const Texts::JsonValue ancestor =
                                Texts::JsonValue::parse(pcontents.str());
                            if (ancestor.contains("textures") &&
                                ancestor.at("textures").isObject() &&
                                ancestor.at("textures").contains("layer0") &&
                                ancestor.at("textures").at("layer0").isString()) {
                                layer0 =
                                    ancestor.at("textures").at("layer0").asString();
                                break;
                            }
                            ref = ancestor.contains("parent") &&
                                          ancestor.at("parent").isString()
                                      ? ancestor.at("parent").asString()
                                      : "";
                        } catch (...) {
                            break;
                        }
                    }
                    if (!layer0.empty()) {
                        icon.sprite = "minecraft/textures/" + layer0 + ".png";
                    }
                }
            } catch (...) {
            }
        }
    }
    if (!icon.blockCube && icon.sprite.empty()) {
        // Fallback for items without a usable model JSON.
        if (const auto blockId = blockIdForItem(itemId)) {
            icon.blockCube = true;
            icon.block = blockIconTextures(static_cast<block::BlockId>(*blockId));
            icon.blockModelName = block::Blocks::getName(
                static_cast<block::BlockId>(*blockId));
            if (render::BlockModelResolver::forBlock(
                    icon.blockModelName).elements.empty())
                icon.blockModelName.clear();
        } else {
            icon.sprite = def->itemTexture;
        }
    }
    if (def->block && def->block->size() > 4 &&
        def->block->compare(def->block->size() - 4, 4, "_bed") == 0) {
        std::string color = def->identifier.substr(
            def->identifier.find(':') + 1);
        if (color.size() > 4 &&
            color.compare(color.size() - 4, 4, "_bed") == 0)
            color.resize(color.size() - 4);
        icon.bedModel = true;
        icon.bedTexture = "minecraft/textures/entity/bed/" + color + ".png";
    }
    g_iconCache[itemId] = icon;
    return icon;
}

namespace {

struct DisplayCache {
    std::unordered_map<std::int64_t, ItemDisplayTransform> transforms;
};
DisplayCache& displayCache() {
    static DisplayCache cache;
    return cache;
}

// Reads assets/minecraft/models/<ref>.json where ref is "item/x" or "block/x".
std::optional<Texts::JsonValue> readModelJson(const std::string& ref) {
    if (g_assetRoot.empty() ||
        (ref.rfind("item/", 0) != 0 && ref.rfind("block/", 0) != 0)) {
        return std::nullopt;
    }
    std::ifstream in(g_assetRoot / "minecraft" / "models" / (ref + ".json"));
    if (!in) return std::nullopt;
    std::ostringstream contents;
    contents << in.rdbuf();
    try {
        return Texts::JsonValue::parse(contents.str());
    } catch (...) {
        return std::nullopt;
    }
}

void readDisplayVec3(const Texts::JsonValue& transform, const char* key,
                     float* out, float fallback) {
    for (int i = 0; i < 3; ++i) out[i] = fallback;
    if (!transform.contains(key) || !transform.at(key).isArray()) return;
    const auto& values = transform.at(key).asArray();
    for (std::size_t i = 0; i < values.size() && i < 3; ++i) {
        if (values[i].isNumber()) out[i] = static_cast<float>(values[i].asNumber());
    }
}

ItemDisplayTransform parseFirstPersonTransform(const Texts::JsonValue& model, bool leftHand) {
    ItemDisplayTransform result;
    if (!model.isObject() || !model.contains("display") || !model.at("display").isObject()) {
        return result;
    }
    const auto& display = model.at("display");
    const char* primary = leftHand ? "firstperson_lefthand" : "firstperson_righthand";
    const char* alternate = leftHand ? "firstperson_righthand" : nullptr;
    for (const char* context : {primary, alternate}) {
        if (context == nullptr) continue;
        if (!display.contains(context) || !display.at(context).isObject()) continue;
        const auto& transform = display.at(context);
        readDisplayVec3(transform, "rotation", result.rotation, 0.0f);
        readDisplayVec3(transform, "translation", result.translation, 0.0f);
        readDisplayVec3(transform, "scale", result.scale, 1.0f);
        result.valid = true;
        return result;
    }
    return result;
}

} // namespace

ItemDisplayTransform parseDisplayTransform(const Texts::JsonValue& model,
                                           const char* primary,
                                           const char* alternate) {
    ItemDisplayTransform result;
    if (!model.isObject() || !model.contains("display") || !model.at("display").isObject()) {
        return result;
    }
    const auto& display = model.at("display");
    for (const char* context : {primary, alternate, "thirdperson"}) {
        if (context == nullptr) continue;
        if (!display.contains(context) || !display.at(context).isObject()) continue;
        const auto& transform = display.at(context);
        readDisplayVec3(transform, "rotation", result.rotation, 0.0f);
        readDisplayVec3(transform, "translation", result.translation, 0.0f);
        readDisplayVec3(transform, "scale", result.scale, 1.0f);
        result.valid = true;
        return result;
    }
    return result;
}

ItemDisplayTransform lookupDisplayTransform(int itemId, bool leftHand,
                                            bool thirdPerson, int variant,
                                            const char* modelRef) {
    const std::int64_t key =
        ((static_cast<std::int64_t>(itemId) * 2 + (leftHand ? 1 : 0)) * 2 +
         (thirdPerson ? 1 : 0)) * 2 + variant;
    if (const auto it = displayCache().transforms.find(key);
        it != displayCache().transforms.end()) {
        return it->second;
    }
    ItemDisplayTransform result;
    const ItemDefinition* def = findById(itemId);
    if (def && !g_assetRoot.empty()) {
        const std::string shortName = def->identifier.substr(def->identifier.find(':') + 1);
        std::string ref = modelRef ? modelRef : "item/" + shortName;
        for (int depth = 0; depth < 8 && !ref.empty(); ++depth) {
            const auto model = readModelJson(ref);
            if (!model) break;
            if (thirdPerson) {
                result = parseDisplayTransform(*model,
                    leftHand ? "thirdperson_lefthand" : "thirdperson_righthand",
                    leftHand ? "thirdperson_righthand" : nullptr);
            } else {
                result = parseFirstPersonTransform(*model, leftHand);
            }
            if (result.valid) break;
            ref.clear();
            if (model->isObject() && model->contains("parent") &&
                model->at("parent").isString()) {
                const std::string parent = model->at("parent").asString();
                if (parent.rfind("item/", 0) == 0 || parent.rfind("block/", 0) == 0) {
                    ref = parent;
                }
            }
        }
    }
    displayCache().transforms[key] = result;
    return result;
}

ItemDisplayTransform firstPersonDisplayTransform(int itemId, bool leftHand) {
    return lookupDisplayTransform(itemId, leftHand, false, 0, nullptr);
}

ItemDisplayTransform thirdPersonDisplayTransform(int itemId, bool leftHand) {
    return lookupDisplayTransform(itemId, leftHand, true, 0, nullptr);
}

ItemDisplayTransform heldItemDisplayTransform(int itemId, bool leftHand,
                                              bool thirdPerson, bool inUse) {
    const ItemDefinition* def = findById(itemId);
    if (def && def->identifier == "minecraft:trident") {
        // Java ItemRenderer.getHeldItemModel: trident always renders the
        // builtin/entity trident_in_hand model; the "throwing" property
        // swaps in trident_throwing while the use action is active.
        return lookupDisplayTransform(itemId, leftHand, thirdPerson,
            inUse ? 1 : 0,
            inUse ? "item/trident_throwing" : "item/trident_in_hand");
    }
    if (def && def->identifier == "minecraft:shield" && inUse) {
        // Java ItemRenderer.getHeldItemModel: while the shield's BLOCK
        // use action is active the raised shield_blocking model (its own
        // display transforms) replaces shield.json.
        if (const item::Item* itemObj = ItemRegistry::itemForId(itemId);
            itemObj && itemObj->getUseAction() == util::UseAction::BLOCK) {
            return lookupDisplayTransform(itemId, leftHand, thirdPerson, 1,
                                          "item/shield_blocking");
        }
    }
    return lookupDisplayTransform(itemId, leftHand, thirdPerson, 0, nullptr);
}

// Java FuelRegistry values in ticks (lava_bucket 20000, blaze_rod 2400,
// coal/charcoal 1600, wooden tools 200, most wood products 300/150,
// saplings/wool 100, wool carpet 67).
int fuelBurnTimeTicks(int itemId) {
    const ItemDefinition* def = ItemRegistry::byId(itemId);
    if (!def) return 0;
    const std::string& id = def->identifier;
    if (id == "minecraft:lava_bucket") return 20000;
    if (id == "minecraft:blaze_rod") return 2400;
    if (id == "minecraft:coal" || id == "minecraft:charcoal") return 1600;
    if (id == "minecraft:bow" || id == "minecraft:fishing_rod") return 300;
    if (id == "minecraft:chest" || id == "minecraft:trapped_chest" ||
        id == "minecraft:barrel") return 300;
    if (id == "minecraft:stick" || id == "minecraft:bowl" ||
        id == "minecraft:bamboo") return 100;
    if (id == "minecraft:wooden_pickaxe" || id == "minecraft:wooden_axe" ||
        id == "minecraft:wooden_shovel" || id == "minecraft:wooden_hoe" ||
        id == "minecraft:wooden_sword") return 200;

    static const char* woods[] = {"oak", "spruce", "birch", "jungle",
                                  "acacia", "dark_oak", "crimson", "warped"};
    for (const char* wood : woods) {
        const std::string prefix = std::string("minecraft:") + wood + "_";
        if (id.compare(0, prefix.size(), prefix) != 0) continue;
        const std::string rest = id.substr(prefix.size());
        if (rest == "log" || rest == "wood" || rest == "hyphae" ||
            rest == "stem" || rest == "planks" || rest == "sign" ||
            rest == "door" || rest == "fence_gate" ||
            rest == "pressure_plate" || rest == "trapdoor" ||
            rest == "button") return 300;
        if (rest == "slab" || rest == "stairs" || rest == "fence") return 150;
        if (rest == "boat") return 1200;
        // Wood-prefixed but not a listed fuel (leaves, saplings, wool...)
        // — fall through to the generic suffix checks below.
        break;
    }
    if (id.size() > 8 && id.compare(id.size() - 8, 8, "_sapling") == 0)
        return 100;
    if (id.size() > 5 && id.compare(id.size() - 5, 5, "_wool") == 0)
        return 100;
    if (id.size() > 7 && id.compare(id.size() - 7, 7, "_carpet") == 0)
        return 67;
    return 0;
}

namespace {

// Item name without the "minecraft:" namespace prefix.
std::string bareItemName(const ItemDefinition* def) {
    if (!def) return {};
    const std::string& id = def->identifier;
    const std::size_t colon = id.find(':');
    return colon == std::string::npos ? id : id.substr(colon + 1);
}

bool hasSuffix(const std::string& s, const char* suffix) {
    const std::size_t n = std::char_traits<char>::length(suffix);
    return s.size() > n && s.compare(s.size() - n, n, suffix) == 0;
}

// Java ToolMaterials durability (WOOD 59, STONE 131, IRON 250,
// DIAMOND 1561, GOLD 32) + NETHERITE (2031, 1.16 value kept for compat).
struct ToolMaterialInfo { const char* name; int uses; };
constexpr ToolMaterialInfo kToolMaterials[] = {
    {"wooden", 59}, {"stone", 131}, {"iron", 250},
    {"golden", 32}, {"diamond", 1561}, {"netherite", 2031},
};
constexpr const char* kToolSuffixes[] = {
    "_sword", "_pickaxe", "_axe", "_shovel", "_hoe",
};

// Java ArmorMaterials durabilityMultiplier * ArmorMaterial.BASE_DURABILITY
// {boots 13, leggings 15, chestplate 16, helmet 11}.
struct ArmorMaterialInfo { const char* name; int multiplier; };
constexpr ArmorMaterialInfo kArmorMaterials[] = {
    {"leather", 5}, {"chainmail", 15}, {"iron", 15}, {"golden", 7},
    {"diamond", 33}, {"netherite", 37}, {"turtle", 25},
};

// Repair-material kind for anvil material repair, mirroring Java's
// getRepairIngredient per item class.
enum class AnvilMaterial {
    None, Planks, Cobblestone, IronIngot, GoldIngot, Diamond,
    NetheriteIngot, Leather, TurtleScute,
};

AnvilMaterial anvilTargetMaterial(const std::string& name) {
    for (const auto& mat : kToolMaterials) {
        for (const char* suffix : kToolSuffixes) {
            if (name == std::string(mat.name) + suffix) {
                if (std::string(mat.name) == "wooden") return AnvilMaterial::Planks;
                if (std::string(mat.name) == "stone") return AnvilMaterial::Cobblestone;
                if (std::string(mat.name) == "iron") return AnvilMaterial::IronIngot;
                if (std::string(mat.name) == "golden") return AnvilMaterial::GoldIngot;
                if (std::string(mat.name) == "diamond") return AnvilMaterial::Diamond;
                return AnvilMaterial::NetheriteIngot;
            }
        }
    }
    for (const char* suffix : {"_boots", "_leggings", "_chestplate", "_helmet"}) {
        if (!hasSuffix(name, suffix)) continue;
        const std::string prefix = name.substr(0, name.size() - std::char_traits<char>::length(suffix));
        for (const auto& mat : kArmorMaterials) {
            if (prefix == mat.name) {
                if (std::string(mat.name) == "leather") return AnvilMaterial::Leather;
                if (std::string(mat.name) == "chainmail" || std::string(mat.name) == "iron")
                    return AnvilMaterial::IronIngot;
                if (std::string(mat.name) == "golden") return AnvilMaterial::GoldIngot;
                if (std::string(mat.name) == "diamond") return AnvilMaterial::Diamond;
                if (std::string(mat.name) == "netherite") return AnvilMaterial::NetheriteIngot;
                return AnvilMaterial::TurtleScute; // turtle
            }
        }
    }
    // Misc damageable items with a fixed repair ingredient.
    if (name == "shears" || name == "flint_and_steel") return AnvilMaterial::IronIngot;
    if (name == "bow" || name == "fishing_rod") {
        // Java: bows/rods repair with sticks.
        return AnvilMaterial::None; // handled by identifier check below
    }
    if (name == "crossbow" || name == "shield") return AnvilMaterial::IronIngot;
    if (name == "trident") return AnvilMaterial::None; // nautilus_shell, below
    return AnvilMaterial::None;
}

bool anvilMaterialIdMatches(AnvilMaterial kind, const std::string& materialId) {
    switch (kind) {
        case AnvilMaterial::Planks: return hasSuffix(materialId, "_planks");
        case AnvilMaterial::Cobblestone: return materialId == "minecraft:cobblestone";
        case AnvilMaterial::IronIngot: return materialId == "minecraft:iron_ingot";
        case AnvilMaterial::GoldIngot: return materialId == "minecraft:gold_ingot";
        case AnvilMaterial::Diamond: return materialId == "minecraft:diamond";
        case AnvilMaterial::NetheriteIngot: return materialId == "minecraft:netherite_ingot";
        case AnvilMaterial::Leather: return materialId == "minecraft:leather";
        case AnvilMaterial::TurtleScute: return materialId == "minecraft:turtle_scute";
        default: return false;
    }
}

} // namespace

int itemMaxDamage(int itemId) {
    const ItemDefinition* def = ItemRegistry::byId(itemId);
    if (!def) return 0;
    const std::string name = bareItemName(def);

    for (const auto& mat : kToolMaterials) {
        for (const char* suffix : kToolSuffixes) {
            if (name == std::string(mat.name) + suffix) return mat.uses;
        }
    }
    // Armor: <material>_<piece>, durability = base[slot] * multiplier.
    for (const char* suffix : {"_boots", "_leggings", "_chestplate", "_helmet"}) {
        if (!hasSuffix(name, suffix)) continue;
        const std::string prefix = name.substr(0, name.size() - std::char_traits<char>::length(suffix));
        for (const auto& mat : kArmorMaterials) {
            if (prefix != mat.name) continue;
            const int slot = std::string(suffix) == "_boots" ? 0
                : std::string(suffix) == "_leggings" ? 1
                : std::string(suffix) == "_chestplate" ? 2 : 3;
            static constexpr int kArmorBase[4] = {13, 15, 16, 11};
            return kArmorBase[slot] * mat.multiplier;
        }
    }
    if (name == "bow") return 384;
    if (name == "elytra") return 432; // Java ElytraItem maxDamage
    if (name == "crossbow") return 465;
    if (name == "fishing_rod") return 64;
    if (name == "shield") return 336;
    if (name == "flint_and_steel") return 64;
    if (name == "shears") return 238;
    if (name == "trident") return 250;
    if (name == "carrot_on_a_stick") return 25;
    if (name == "warped_fungus_on_a_stick") return 100;
    return 0;
}

bool anvilMaterialRepairsItem(int targetId, int materialId) {
    const ItemDefinition* target = ItemRegistry::byId(targetId);
    const ItemDefinition* material = ItemRegistry::byId(materialId);
    if (!target || !material || itemMaxDamage(targetId) <= 0) return false;
    const std::string tname = bareItemName(target);
    const std::string mid = material->identifier;
    const AnvilMaterial kind = anvilTargetMaterial(tname);
    if (kind != AnvilMaterial::None)
        return anvilMaterialIdMatches(kind, mid);
    // Fixed-ingredient specials that don't fit the material table.
    if (tname == "bow" || tname == "fishing_rod")
        return mid == "minecraft:stick";
    if (tname == "trident") return mid == "minecraft:nautilus_shell";
    // Java ElytraItem.isValidRepairItem.
    if (tname == "elytra") return mid == "minecraft:phantom_membrane";
    return false;
}

int itemMaxStackCount(int itemId) {
    const ItemDefinition* def = ItemRegistry::byId(itemId);
    if (!def) return 64;
    // Explicit registry override (the unstackable table registers 1).
    if (def->maxCount != 64) return def->maxCount;
    // Damageable items (tools, weapons, armor, bows...) never stack.
    if (itemMaxDamage(itemId) > 0) return 1;
    const std::string& id = def->identifier;
    const std::string name =
        id.substr(id.find(':') == std::string::npos ? 0 : id.find(':') + 1);
    auto endsWith = [&](const char* suffix) {
        const std::size_t n = std::char_traits<char>::length(suffix);
        return name.size() > n && name.compare(name.size() - n, n, suffix) == 0;
    };
    // Java maxCount(16): pearls, snowballs, eggs, XP bottles, signs,
    // banners, beds, the empty bucket and written books.
    if (name == "ender_pearl" || name == "snowball" || name == "egg" ||
        name == "experience_bottle" || name == "bucket" ||
        name == "written_book" ||
        endsWith("_sign") || endsWith("_banner") || endsWith("_bed"))
        return 16;
    // Java maxCount(1): writable/enchanted/knowledge books, potions and
    // dragon breath, music discs, boats, minecarts, filled buckets,
    // saddle, totem, armor stand.
    if (name == "writable_book" || name == "enchanted_book" ||
        name == "knowledge_book" || name == "potion" ||
        name == "splash_potion" || name == "lingering_potion" ||
        name == "dragon_breath" || name == "minecart" ||
        name == "water_bucket" || name == "lava_bucket" ||
        name == "milk_bucket" || name == "saddle" ||
        name == "totem_of_undying" || name == "armor_stand" ||
        endsWith("_stew") ||
        name.rfind("music_disc", 0) == 0 ||
        name.rfind("disc_fragment", 0) == 0 ||
        endsWith("_boat") || endsWith("_minecart"))
        return 1;
    return 64;
}

CombatAttributes combatAttributesForItem(int itemId) {
    // Java item attribute modifiers (SwordItem/AxeItem/MiningToolItem/
    // HoeItem/TridentItem): ATTACK_DAMAGE base 1.0 + modifier,
    // ATTACK_SPEED base 4.0 + modifier. ToolMaterial.attackDamage:
    // wood 0, stone 1, iron 2, diamond 3, gold 0.
    const ItemDefinition* def = findById(itemId);
    if (!def) return {};
    const std::string id = def->identifier;
    const std::string name =
        id.substr(id.find(':') == std::string::npos ? 0 : id.find(':') + 1);
    auto tierOf = [&](const char* prefix) -> int {
        if (name.rfind(prefix, 0) != 0) return -1;
        if (name.rfind("wooden_", 0) == 0 || name.rfind("golden_", 0) == 0)
            return 0;
        if (name.rfind("stone_", 0) == 0) return 1;
        if (name.rfind("iron_", 0) == 0) return 2;
        if (name.rfind("diamond_", 0) == 0) return 3;
        return -1;
    };
    CombatAttributes out;
    if (name == "trident") {
        // TridentItem: +8.0 damage, -2.9 speed.
        out.attackDamage = 1.0f + 8.0f;
        out.attackSpeed = 4.0f - 2.9f;
        return out;
    }
    int tier = -1;
    float dmgMod = 0.0f, speedMod = 0.0f;
    if (name.size() > 7 && name.compare(name.size() - 7, 7, "_sword") == 0 &&
        (tier = tierOf("")) >= 0) {
        // SwordItem: damage = 3 + tier, speed -2.4.
        dmgMod = 3.0f + tier;
        speedMod = -2.4f;
    } else if (name.size() > 4 && name.compare(name.size() - 4, 4, "_axe") == 0 &&
               (tier = tierOf("")) >= 0) {
        // AxeItem: per-tier damage arg + tier damage; speed per tier.
        static const float kAxeDmg[] = {6.0f, 7.0f, 6.0f, 5.0f, 6.0f};
        static const float kAxeSpeed[] = {-3.2f, -3.2f, -3.1f, -3.0f, -3.0f};
        const int t = name.rfind("wooden_", 0) == 0 ? 0
                    : name.rfind("stone_", 0) == 0 ? 1
                    : name.rfind("iron_", 0) == 0 ? 2
                    : name.rfind("diamond_", 0) == 0 ? 3 : 4;
        dmgMod = kAxeDmg[t] + tier;
        speedMod = kAxeSpeed[t];
    } else if (name.size() > 9 &&
               name.compare(name.size() - 9, 9, "_pickaxe") == 0 &&
               (tier = tierOf("")) >= 0) {
        // PickaxeItem: damage = 1 + tier, speed -2.8.
        dmgMod = 1.0f + tier;
        speedMod = -2.8f;
    } else if (name.size() > 7 &&
               name.compare(name.size() - 7, 7, "_shovel") == 0 &&
               (tier = tierOf("")) >= 0) {
        // ShovelItem: damage = 1.5 + tier, speed -3.0.
        dmgMod = 1.5f + tier;
        speedMod = -3.0f;
    } else if (name.size() > 4 && name.compare(name.size() - 4, 4, "_hoe") == 0 &&
               (tier = tierOf("")) >= 0) {
        // HoeItem: flat 0 damage modifier, per-tier speed.
        static const float kHoeSpeed[] = {-3.0f, -2.0f, -1.0f, 0.0f, -3.0f};
        const int t = name.rfind("wooden_", 0) == 0 ? 0
                    : name.rfind("stone_", 0) == 0 ? 1
                    : name.rfind("iron_", 0) == 0 ? 2
                    : name.rfind("diamond_", 0) == 0 ? 3 : 4;
        dmgMod = 0.0f;
        speedMod = kHoeSpeed[t];
    }
    out.attackDamage = 1.0f + dmgMod;
    out.attackSpeed = 4.0f + speedMod;
    return out;
}

float attackCooldownTicks(const CombatAttributes& attrs) {
    // Java getAttackCooldownProgressPerTick: (1 / attackSpeed) * 20 —
    // the number of ticks for the cooldown meter to fully charge.
    if (attrs.attackSpeed <= 0.0f) return 20.0f;
    return 20.0f / attrs.attackSpeed;
}

bool isSwordItem(int itemId) {
    const ItemDefinition* def = findById(itemId);
    if (!def) return false;
    const std::string& id = def->identifier;
    const std::string name =
        id.substr(id.find(':') == std::string::npos ? 0 : id.find(':') + 1);
    return name.size() > 7 &&
           name.compare(name.size() - 7, 7, "_sword") == 0;
}

bool hasAttackAttributes(int itemId) {
    // Same recognition as combatAttributesForItem's weapon/tool branches.
    const ItemDefinition* def = findById(itemId);
    if (!def) return false;
    const std::string& id = def->identifier;
    const std::string name =
        id.substr(id.find(':') == std::string::npos ? 0 : id.find(':') + 1);
    if (name == "trident") return true;
    auto tierPrefix = [&]() {
        return name.rfind("wooden_", 0) == 0 || name.rfind("golden_", 0) == 0 ||
               name.rfind("stone_", 0) == 0 || name.rfind("iron_", 0) == 0 ||
               name.rfind("diamond_", 0) == 0;
    };
    if (!tierPrefix()) return false;
    static const char* const kSuffixes[] = {
        "_sword", "_axe", "_pickaxe", "_shovel", "_hoe"};
    for (const char* s : kSuffixes) {
        const std::size_t n = std::char_traits<char>::length(s);
        if (name.size() > n && name.compare(name.size() - n, n, s) == 0)
            return true;
    }
    return false;
}

} // namespace inventory
