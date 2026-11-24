#pragma once

#include "inventory/ItemStack.h"

#include <array>
#include <filesystem>

namespace world {

// Result of matching a 3x3 crafting grid against the recipe book, mirroring
// Java's RecipeFinder + ShapedRecipe/ShapelessRecipe match and craft output.
struct CraftingMatch {
    inventory::ItemStack result;
    // Grid slots (0-8, row-major) the matched recipe consumes one item
    // from. Every other grid slot must be empty for the match to be valid.
    std::array<int, 9> consume{};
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

    // First matching recipe wins, like Java's
    // RecipeManager.getFirstMatch(RecipeType.CRAFTING).
    static CraftingMatch matchCrafting(
        const std::array<inventory::ItemStack, 9>& grid);
};

} // namespace world
