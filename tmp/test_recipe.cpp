#include "world/RecipeManager.h"
#include "inventory/ItemRegistry.h"
#include "block/Blocks.h"

#include <array>
#include <cstdio>
#include <filesystem>

using inventory::ItemStack;

static int g_failures = 0;

static void check(bool cond, const char* name) {
    std::printf("%s %s\n", cond ? "PASS" : "FAIL", name);
    if (!cond) ++g_failures;
}

static ItemStack mk(const char* name, int count = 1) {
    const auto* def = inventory::ItemRegistry::byIdentifier(name);
    if (!def) {
        std::printf("missing item %s\n", name);
        ++g_failures;
        return {};
    }
    return ItemStack(def->id, count);
}

static void put(std::array<ItemStack, 9>& grid, int i, ItemStack s) {
    grid[static_cast<std::size_t>(i)] = std::move(s);
}

int main() {
    const std::filesystem::path root = "/Users/zhengzhengyiyi/Desktop/javastone";
    block::Blocks::initialize(root / "assets");
    inventory::ItemRegistry::initialize(root / "assets");
    world::RecipeManager::initialize(root / "assets");

    // 1. Crafting table recipe itself: 4 planks in 2x2 -> crafting_table.
    {
        std::array<ItemStack, 9> grid{};
        put(grid, 0, mk("minecraft:oak_planks"));
        put(grid, 1, mk("minecraft:oak_planks"));
        put(grid, 3, mk("minecraft:oak_planks"));
        put(grid, 4, mk("minecraft:oak_planks"));
        auto m = world::RecipeManager::matchCrafting(grid);
        check(m.valid, "crafting_table 2x2 match");
        const auto* def = inventory::ItemRegistry::byId(m.result.item);
        check(def && def->identifier == "minecraft:crafting_table",
              "crafting_table result item");
        check(m.consume[0] && m.consume[1] && m.consume[3] && m.consume[4] &&
                  !m.consume[2] && !m.consume[5],
              "crafting_table consume mask");
    }

    // 2. Same recipe at a different offset (bottom-right of grid).
    {
        std::array<ItemStack, 9> grid{};
        put(grid, 4, mk("minecraft:birch_planks"));
        put(grid, 5, mk("minecraft:birch_planks"));
        put(grid, 7, mk("minecraft:birch_planks"));
        put(grid, 8, mk("minecraft:birch_planks"));
        auto m = world::RecipeManager::matchCrafting(grid);
        check(m.valid, "crafting_table offset match");
    }

    // 3. Sticks: shaped 1x2 vertical pair of planks (tag), count=4.
    {
        std::array<ItemStack, 9> grid{};
        put(grid, 2, mk("minecraft:spruce_planks"));
        put(grid, 5, mk("minecraft:spruce_planks", 3));
        auto m = world::RecipeManager::matchCrafting(grid);
        check(m.valid, "sticks shaped match");
        const auto* def = inventory::ItemRegistry::byId(m.result.item);
        check(def && def->identifier == "minecraft:stick", "sticks result");
        if (m.valid) check(m.result.count == 4, "sticks count=4");
    }

    // 4. A lone non-recipe item matches nothing.
    {
        std::array<ItemStack, 9> grid{};
        put(grid, 4, mk("minecraft:diamond"));
        auto m = world::RecipeManager::matchCrafting(grid);
        check(!m.valid, "single diamond no match");
    }

    // 5. Planks from log: shapeless 1 log -> 4 planks.
    {
        std::array<ItemStack, 9> grid{};
        put(grid, 0, mk("minecraft:oak_log", 1));
        auto m = world::RecipeManager::matchCrafting(grid);
        check(m.valid, "planks from log match");
        if (m.valid) {
            check(m.result.count == 4, "planks count=4");
            const auto* def = inventory::ItemRegistry::byId(m.result.item);
            check(def && def->identifier == "minecraft:oak_planks",
                  "planks result item");
        }
    }

    // 6. Tag ingredient: any *_planks tag item works (wool -> string needs
    // 4 wool shapeless; use coal -> torch shaped).
    {
        // Torch: coal above stick (shaped, tag coals).
        std::array<ItemStack, 9> grid{};
        put(grid, 1, mk("minecraft:coal"));
        put(grid, 4, mk("minecraft:stick"));
        auto m = world::RecipeManager::matchCrafting(grid);
        check(m.valid, "torch shaped match");
        if (m.valid) {
            const auto* def = inventory::ItemRegistry::byId(m.result.item);
            check(def && def->identifier == "minecraft:torch",
                  "torch result item");
        }
    }

    // 7. Shaped must reject extra item outside pattern.
    {
        std::array<ItemStack, 9> grid{};
        put(grid, 0, mk("minecraft:oak_planks"));
        put(grid, 1, mk("minecraft:oak_planks"));
        put(grid, 3, mk("minecraft:oak_planks"));
        put(grid, 4, mk("minecraft:oak_planks"));
        put(grid, 8, mk("minecraft:dirt"));
        auto m = world::RecipeManager::matchCrafting(grid);
        // dirt could match another recipe, so only check it's not the
        // crafting_table consume pattern.
        if (m.valid) {
            bool isTable = m.consume[0] && m.consume[1] && m.consume[3] &&
                           m.consume[4];
            check(!isTable, "extra item rejects crafting_table pattern");
        }
    }

    // 8. Empty grid -> no match.
    {
        std::array<ItemStack, 9> grid{};
        auto m = world::RecipeManager::matchCrafting(grid);
        check(!m.valid, "empty grid no match");
    }

    std::printf("%s (%d failures)\n", g_failures ? "FAILURES" : "ALL PASS",
                g_failures);
    return g_failures ? 1 : 0;
}
