#pragma once

#include "inventory/Inventory.h"
#include "inventory/ItemStack.h"

#include <algorithm>
#include <functional>
#include <vector>

namespace inventory {

/**
 * Java net.minecraft.inventory.CraftingInventory: the item grid inside a
 * crafting interface (3x3 table or 2x2 player grid). Implements Inventory
 * and RecipeInputProvider — provideRecipeInputs forwards every stack to
 * the finder like Java's finder.addNormalItem(stack) loop.
 *
 * The ScreenHandler handler is reduced to its onContentChanged callback:
 * Java calls handler.onContentChanged(this) after every mutation that can
 * change the craft result; our containers recompute their result slot
 * there (CraftingTableContainer.slotsChanged -> updateResult).
 */
class CraftingInventory final : public Inventory {
public:
    // Java CraftingInventory(ScreenHandler handler, int width, int height).
    // onContentChanged replaces handler.onContentChanged(this).
    using ContentChangedHandler =
        std::function<void(const CraftingInventory&)>;

    CraftingInventory(ContentChangedHandler onContentChanged,
                      int width, int height);

    int size() const override { return static_cast<int>(stacks_.size()); }
    int getWidth() const { return width_; }
    int getHeight() const { return height_; }

    bool isEmpty() const override {
        for (const ItemStack& stack : stacks_) {
            if (!stack.isEmpty()) return false;
        }
        return true;
    }

    ItemStack getStack(int slot) const override {
        if (slot < 0 || slot >= size()) return ItemStack{};
        return stacks_[static_cast<std::size_t>(slot)];
    }

    // Java removeStack(slot): Inventories.removeStack — bounds-checked,
    // no content-changed notification (Java doesn't notify here either).
    ItemStack removeStack(int slot) override {
        if (slot < 0 || slot >= size()) return ItemStack{};
        ItemStack taken = stacks_[static_cast<std::size_t>(slot)];
        stacks_[static_cast<std::size_t>(slot)] = ItemStack{};
        return taken;
    }

    // Java removeStack(slot, amount): Inventories.splitStack — splits
    // `amount` off and notifies the handler only when non-empty.
    ItemStack removeStack(int slot, int amount) override {
        if (slot < 0 || slot >= size() || amount <= 0) return ItemStack{};
        ItemStack& stack = stacks_[static_cast<std::size_t>(slot)];
        if (stack.isEmpty()) return ItemStack{};
        const int take = std::min(amount, stack.count);
        ItemStack result = stack;
        result.count = take;
        stack.count -= take;
        if (stack.count <= 0) stack = ItemStack{};
        if (!result.isEmpty()) onContentChanged_( *this);
        return result;
    }

    void setStack(int slot, const ItemStack& stack) override {
        if (slot < 0 || slot >= size()) return;
        stacks_[static_cast<std::size_t>(slot)] = stack;
        onContentChanged_(*this);
    }

    void markDirty() override {}

    bool canPlayerUse(const entity::PlayerEntity*) const override {
        return true;
    }

    // Java clear(): DefaultedList.clear() — empties the backing list.
    void clear() override { stacks_.clear(); }

    // Java RecipeInputProvider.provideRecipeInputs(RecipeFinder): every
    // stack goes through finder.addNormalItem. Finder is duck-typed until
    // the Recipes section lands RecipeFinder.
    template <typename Finder>
    void provideRecipeInputs(Finder& finder) const {
        for (const ItemStack& stack : stacks_) {
            finder.addNormalItem(stack);
        }
    }

private:
    std::vector<ItemStack> stacks_;
    int width_;
    int height_;
    ContentChangedHandler onContentChanged_;
};

} // namespace inventory
