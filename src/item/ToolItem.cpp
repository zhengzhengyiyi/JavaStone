#include "item/ToolItem.h"

#include "block/Blocks.h"
#include "item/ToolData.h"

#include <string>
#include <string_view>

namespace item {
namespace {

std::string shortName(const block::BlockDefinition& block) {
    const std::string& name = block.name;
    const std::size_t colon = name.find(':');
    return colon == std::string::npos ? name : name.substr(colon + 1);
}

bool startsWith(const std::string& value, const std::string& prefix) {
    return value.size() >= prefix.size() && value.compare(0, prefix.size(), prefix) == 0;
}

bool endsWith(const std::string& value, const std::string& suffix) {
    return value.size() >= suffix.size() &&
           value.compare(value.size() - suffix.size(), suffix.size(), suffix) == 0;
}

bool contains(const std::string& value, const std::string& needle) {
    return value.find(needle) != std::string::npos;
}

bool hasTag(const block::BlockDefinition& block,
            std::initializer_list<std::string_view> tags) {
    return ToolData::matchesAnyTag(block.name, tags);
}

// Material.WOOD, plus the PART-material blocks PickaxeItem/AxeItem list in
// their explicit effective-block sets (buttons, ladder, pumpkin family).
bool isWoodBlock(const block::BlockDefinition& block, const std::string& n) {
    if (hasTag(block, {"planks", "logs", "wooden_buttons", "wooden_doors",
                       "wooden_fences", "wooden_pressure_plates",
                       "wooden_slabs", "wooden_stairs", "wooden_trapdoors",
                       "banners", "signs", "standing_signs", "wall_signs"})) {
        return true;
    }

    static const char* const kUtility[] = {
        "bookshelf", "chest", "trapped_chest", "crafting_table", "barrel",
        "composter", "lectern", "loom", "cartography_table", "fletching_table",
        "smithing_table", "note_block", "jukebox", "daylight_detector",
        "campfire", "mushroom_stem", "brown_mushroom_block",
        "red_mushroom_block", "bee_nest", "beehive", "ladder"
    };
    for (const char* name : kUtility) {
        if (n == name) return true;
    }

    std::string base = n;
    if (startsWith(base, "stripped_")) base.erase(0, 9);
    static const char* const kWoodPrefixes[] = {
        "oak_", "spruce_", "birch_", "jungle_", "acacia_", "dark_oak_"
    };
    static const char* const kWoodSuffixes[] = {
        "log", "wood", "planks", "stairs", "slab", "fence", "fence_gate",
        "door", "trapdoor", "button", "pressure_plate", "sign",
        "wall_sign"
    };
    for (const char* prefix : kWoodPrefixes) {
        if (!startsWith(base, prefix)) continue;
        const std::string rest = base.substr(std::string(prefix).size());
        for (const char* suffix : kWoodSuffixes) {
            if (rest == suffix) return true;
        }
    }
    return false;
}

// Material.PLANT / REPLACEABLE_PLANT / UNUSED_PLANT approximated by the
// vanilla small_flowers/saplings tags plus the plant names the tags do not
// cover (crops, stems, tall plants, nether flora).
bool isPlantBlock(const block::BlockDefinition& block, const std::string& n) {
    if (hasTag(block, {"small_flowers", "saplings"})) return true;

    static const char* const kPlants[] = {
        "wheat", "carrots", "potatoes", "beetroots", "melon_stem",
        "pumpkin_stem", "attached_melon_stem", "attached_pumpkin_stem",
        "grass", "fern", "tall_grass", "large_fern", "dead_bush", "vine",
        "sweet_berry_bush", "sugar_cane", "brown_mushroom", "red_mushroom",
        "nether_wart", "chorus_plant", "chorus_flower", "crimson_fungus",
        "warped_fungus", "nether_sprouts", "hanging_roots", "spore_blossom",
        "small_dripleaf", "big_dripleaf", "pink_petals", "torchflower",
        "pitcher_plant", "sunflower", "peony", "rose_bush", "lilac"
    };
    for (const char* plant : kPlants) {
        if (n == plant) return true;
    }
    return false;
}

bool isLeavesBlock(const block::BlockDefinition& block, const std::string& n) {
    return hasTag(block, {"leaves"}) || endsWith(n, "_leaves") ||
           n == "leaves" || n == "azalea_leaves";
}

bool isWoolBlock(const block::BlockDefinition& block, const std::string& n) {
    return hasTag(block, {"wool"}) || n == "wool" || endsWith(n, "_wool");
}

bool isBambooBlock(const std::string& n) { return n == "bamboo"; }

bool isPumpkinMaterial(const std::string& n) {
    return n == "pumpkin" || n == "carved_pumpkin" ||
           n == "jack_o_lantern" || n == "melon";
}

bool isSnowBlock(const std::string& n) {
    return n == "snow" || n == "snow_layer" || n == "snow_block";
}

bool isCobweb(const std::string& n) { return n == "cobweb"; }

bool isIce(const std::string& n) {
    return n == "ice" || n == "packed_ice" || n == "blue_ice";
}

bool isAnvil(const std::string& n) {
    return contains(n, "anvil") || n == "grindstone";
}

// Material.STONE / METAL / ANVIL approximation. requiresTool() materials are
// the only ones that change the 30-vs-100 divisor, so PART/WOOD/PLANT names
// must stay out of this set even when a tool still gets mining speed from an
// explicit effective-block list (rails, ice, shulker boxes, stone button).
bool isStoneMaterialName(const std::string& n) {
    if (startsWith(n, "infested_")) return false; // Material.CLAY
    if (n == "stone_button") return false;       // Material.PART
    if (n == "redstone_wire" || n == "redstone_torch" ||
        n == "redstone_wall_torch" || n == "redstone_lamp") {
        return false; // Material.PART / REDSTONE_LAMP break by hand
    }
    if (endsWith(n, "_concrete_powder")) return false; // Material.SAND
    return contains(n, "stone") || contains(n, "brick") ||
           contains(n, "sandstone") || contains(n, "quartz") ||
           contains(n, "purpur") || contains(n, "prismarine") ||
           contains(n, "terracotta") || contains(n, "concrete") ||
           contains(n, "granite") || contains(n, "diorite") ||
           contains(n, "andesite") || contains(n, "basalt") ||
           contains(n, "blackstone") || contains(n, "deepslate") ||
           contains(n, "tuff") || contains(n, "_ore") || n == "ore" ||
           n == "netherrack" || n == "obsidian" || n == "magma_block" ||
           n == "coal_block" || n == "bone_block" || n == "bedrock" ||
           n == "furnace" || n == "smoker" || n == "blast_furnace" ||
           n == "stonecutter" || n == "observer" || n == "dropper" ||
           n == "dispenser" || n == "enchanting_table" || n == "ender_chest" ||
           n == "end_portal_frame" || n == "petrified_oak_slab";
}

bool isMetalMaterialName(const std::string& n) {
    static const char* const kMetal[] = {
        "hopper", "cauldron", "brewing_stand", "light_weighted_pressure_plate",
        "heavy_weighted_pressure_plate", "command_block",
        "repeating_command_block", "chain_command_block", "structure_block",
        "jigsaw", "bell", "lantern", "soul_lantern", "chain"
    };
    for (const char* name : kMetal) {
        if (n == name) return true;
    }
    // Ore blocks are Material.STONE (handled above); the *_block forms and
    // iron work blocks are Material.METAL.
    return contains(n, "iron") || contains(n, "gold") ||
           contains(n, "diamond") || contains(n, "emerald") ||
           contains(n, "lapis") || n == "redstone_block" ||
           contains(n, "copper");
}

bool isStoneLikeBlock(const block::BlockDefinition& block, const std::string& n) {
    return block.naturalStone || isStoneMaterialName(n) ||
           isMetalMaterialName(n) || isAnvil(n);
}

bool isPickaxeFastBlock(const block::BlockDefinition& block, const std::string& n) {
    if (isStoneLikeBlock(block, n)) return true;
    // PickaxeItem.EFFECTIVE_BLOCKS entries whose Material is not STONE/METAL/
    // ANVIL: ice family, rails, shulker boxes, stone button.
    if (isIce(n) || hasTag(block, {"rails"}) || n == "stone_button" ||
        n == "shulker_box" || endsWith(n, "_shulker_box")) {
        return true;
    }
    // The vanilla ice tag also contains frosted_ice, which Java's
    // EFFECTIVE_BLOCKS omits.
    return hasTag(block, {"ice"}) && n != "frosted_ice";
}

bool isAxeFastBlock(const block::BlockDefinition& block, const std::string& n) {
    return isWoodBlock(block, n) || isPlantBlock(block, n) ||
           isBambooBlock(n) || isPumpkinMaterial(n);
}

bool isShovelBlock(const block::BlockDefinition& block, const std::string& n) {
    if (hasTag(block, {"dirt_like", "sand"})) return true;
    return n == "gravel" || n == "clay" || isSnowBlock(n) ||
           n == "soul_sand" || n == "grass_path" || n == "farmland" ||
           endsWith(n, "_concrete_powder");
}

bool isTripwire(const std::string& n) { return n == "tripwire"; }
bool isRedstoneWire(const std::string& n) { return n == "redstone_wire"; }

} // namespace

ToolItem::ToolItem(int id, Kind kind, float miningSpeed, int miningLevel)
    : Item(id), kind_(kind), miningSpeed_(miningSpeed), miningLevel_(miningLevel) {}

float ToolItem::getMiningSpeed(const block::BlockDefinition& block) const {
    const std::string n = shortName(block);
    switch (kind_) {
    case Kind::PICKAXE:
        return isPickaxeFastBlock(block, n) ? miningSpeed_ : 1.0f;
    case Kind::AXE:
        return isAxeFastBlock(block, n) ? miningSpeed_ : 1.0f;
    case Kind::SHOVEL:
        return isShovelBlock(block, n) ? miningSpeed_ : 1.0f;
    case Kind::SWORD:
        if (isCobweb(n)) return 15.0f;
        if (isPlantBlock(block, n) || isLeavesBlock(block, n) ||
            isPumpkinMaterial(n)) {
            return 1.5f;
        }
        return 1.0f;
    case Kind::SHEARS:
        if (isCobweb(n) || isLeavesBlock(block, n)) return 15.0f;
        if (isWoolBlock(block, n)) return 5.0f;
        return 1.0f;
    }
    return 1.0f;
}

bool ToolItem::isEffectiveOn(const block::BlockDefinition& block) const {
    const std::string n = shortName(block);
    switch (kind_) {
    case Kind::PICKAXE: {
        if (n == "obsidian") return miningLevel_ >= 3;
        if (n == "iron_ore" || n == "iron_block" || n == "lapis_ore" ||
            n == "lapis_block") {
            return miningLevel_ >= 1;
        }
        if (n == "diamond_ore" || n == "diamond_block" || n == "emerald_ore" ||
            n == "emerald_block" || n == "gold_ore" || n == "gold_block" ||
            n == "redstone_ore") {
            return miningLevel_ >= 2;
        }
        return isStoneLikeBlock(block, n);
    }
    case Kind::SHOVEL:
        return n == "snow" || n == "snow_block";
    case Kind::SWORD:
        return isCobweb(n);
    case Kind::SHEARS:
        return isCobweb(n) || isRedstoneWire(n) || isTripwire(n);
    case Kind::AXE:
        return false;
    }
    return false;
}

bool blockCanBreakByHand(const block::BlockDefinition& block) {
    const std::string n = shortName(block);
    // Material.requiresTool(): STONE, METAL, ANVIL, SNOW, SNOW_BLOCK, COBWEB,
    // BARRIER. Everything else keeps Java's breakByHand=true divisor of 30.
    return !(isStoneLikeBlock(block, n) || isSnowBlock(n) || isCobweb(n) ||
             n == "barrier");
}

} // namespace item
