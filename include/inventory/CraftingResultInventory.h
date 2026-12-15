#pragma once

#include "inventory/Inventory.h"
#include "inventory/ItemStack.h"

#include <string>
#include <vector>

namespace inventory {

/**
 * Java net.minecraft.inventory.CraftingResultInventory: the single result
 * slot of a crafting interface. Implements Inventory and RecipeUnlocker —
 * lastRecipe mirrors Java's Recipe<?> field; our recipe system is
 * id-based so it stores the recipe registry id ("" = no recipe).
 */
class CraftingResultInventory final : public Inventory {
public:
    CraftingResultInventory() : stacks_(1, ItemStack{}) {}

    int size() const override { return 1; }

    bool isEmpty() const override {
        for (const ItemStack& stack : stacks_) {
            if (!stack.isEmpty()) return false;
        }
        return true;
    }

    // Java getStack ignores the slot index — the inventory has exactly
    // one stack.
    ItemStack getStack(int slot) const override {
        (void)slot;
        return stacks_.empty() ? ItemStack{} : stacks_[0];
    }

    ItemStack removeStack(int slot, int amount) override {
        (void)slot; (void)amount;
        // Java: Inventories.removeStack(this.stacks, 0).
        if (stacks_.empty()) return ItemStack{};
        ItemStack taken = stacks_[0];
        stacks_[0] = ItemStack{};
        return taken;
    }

    ItemStack removeStack(int slot) override {
        return removeStack(slot, 0);
    }

    void setStack(int slot, const ItemStack& stack) override {
        (void)slot;
        if (stacks_.empty()) stacks_.push_back(stack);
        else stacks_[0] = stack;
    }

    void markDirty() override {}

    bool canPlayerUse(const entity::PlayerEntity*) const override {
        return true;
    }

    void clear() override { stacks_.clear(); }

    // Java RecipeUnlocker.setLastRecipe / getLastRecipe. Recipe<?> maps
    // to our recipe registry id ("" = none).
    void setLastRecipe(const std::string& recipeId) { lastRecipeId_ = recipeId; }
    const std::string& getLastRecipe() const { return lastRecipeId_; }

private:
    std::vector<ItemStack> stacks_;
    std::string lastRecipeId_;
};

} // namespace inventory
