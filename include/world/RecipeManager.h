#pragma once

#include "inventory/ItemStack.h"

#include <array>
#include <filesystem>

namespace world {

// Result of matching a 3x3 crafting grid against the recipe book, mirroring
// Java's RecipeFinder + ShapedRecipe/ShapelessRecipe match and craft output.
struct CraftingMatch {
    inventory::ItemStack result;
    // How many items each grid slot (0-8, row-major) loses on craft: 1 for
    // normal recipes, the whole stack for special firework recipes (Java
    // SpecialCraftingRecipe consumes every non-empty grid stack). Every
    // other grid slot must be empty for the match to be valid.
    std::array<int, 9> consume{};
    // Java recipe registry id ("minecraft:planks" etc.) — used by the
    // recipe_unlocked advancement trigger when the result is crafted.
    std::string recipeId;
    bool valid = false;
};

/**
 * RecipeManager loads the vanilla datapack recipes under
 * data/minecraft/recipes (crafting_shaped + crafting_shapeless) plus the
 * item/block tags under data/minecraft/tags that recipe ingredients
 * reference. Cooking, stonecutting and special recipes are parsed but not
 * matched — they belong to other containers.
 */
class RecipeManager {
public:
    // assetRoot is the assets/ directory; the datapack lives in its sibling
    // data/ directory (same convention as LootTables::initialize).
    static void initialize(const std::filesystem::path& assetRoot);

    // Forces the datapack parse now. Java loads recipes inside
    // RecipeManager's JsonDataLoader.apply during reloadDataPacks — i.e.
    // when the world/server loads — so callers should invoke this at world
    // load rather than paying the parse cost on the first craft.
    static void preload();

    // First matching recipe wins, like Java's
    // RecipeManager.getFirstMatch(RecipeType.CRAFTING).
    static CraftingMatch matchCrafting(
        const std::array<inventory::ItemStack, 9>& grid);

    // Player-inventory 2x2 crafting (Java PlayerContainer). The grid is
    // padded into the top-left 2x2 of a 3x3 array — every 2x2 arrangement is
    // preserved, and 3x3-only recipes can't match anyway. consume[] indices
    // in the result are in the padded 3x3 space: grid slot g (col=g%2,
    // row=g/2) maps to padded index (g/2)*3 + (g%2).
    static CraftingMatch matchCrafting2x2(
        const std::array<inventory::ItemStack, 4>& grid);

    // Java RecipeType: SMELTING / BLASTING / SMOKING / CAMPFIRE_COOKING.
    enum class CookType { Smelting, Blasting, Smoking, Campfire };

    // Result of matching a furnace-family input item (Java
    // AbstractCookingRecipe.match + getCookTime/getExperience).
    struct CookingMatch {
        inventory::ItemStack result;
        int cookTime = 200;  // ticks
        float experience = 0.0f;
        std::string recipeId;   // "minecraft:coal_from_smelting" etc.
        bool valid = false;
    };

    // First recipe whose ingredient accepts itemId wins.
    static CookingMatch matchCooking(int itemId, CookType type);

    // Item-tag expansion used by advancement item predicates
    // ({"tag": "minecraft:planks"}). Tries the items/ tag table first,
    // then blocks/ (same fallback the recipe ingredient parser uses).
    // Returns an empty vector for unknown tags.
    static const std::vector<int>& itemTagMembers(const std::string& tagName);
};

} // namespace world
