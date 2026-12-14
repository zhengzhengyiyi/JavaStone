#include "client/gui/screen/ingame/CraftingScreen.h"

#include "inventory/ItemRegistry.h"
#include "stat/Stats.h"
#include "world/RecipeManager.h"

#include <GLFW/glfw3.h>

namespace Client::Gui::Screens::InGame {

namespace {
constexpr int SLOT_PITCH = 18;
} // namespace

CraftingScreen::CraftingScreen(std::string title,
                               std::shared_ptr<inventory::PlayerInventory> inventory,
                               std::array<inventory::ItemStack, 9> grid,
                               inventory::ItemStack result,
                               SlotChangedCallback onSlotChanged,
                               CraftCallback onCraft,
                               CloseCursorCallback onCloseCursor,
                               CloseCallback onClose,
                               SlotClickCallback onSlotClick,
                               DropStackCallback onDropStack)
    : AbstractInventoryScreen(std::move(title), std::move(inventory),
                              std::move(onSlotChanged), std::move(onClose),
                              false, std::move(onSlotClick),
                              std::move(onDropStack)),
      grid_(std::move(grid)),
      result_(std::move(result)),
      onCraft_(std::move(onCraft)),
      onCloseCursor_(std::move(onCloseCursor)) {
}

void CraftingScreen::drawBackground(const DrawContext& context) const {
    // Like Java's CraftingTableScreen: blit the (0,0,176,166) region of
    // crafting_table.png over the whole panel.
    if (!context.image) return;
    context.image("minecraft/textures/gui/container/crafting_table.png",
                  panelX_, panelY_, panelW_ * scale_, panelHeight() * scale_,
                  0, 0, 176, 166, 256, 256, 0xffffffffu);
}

std::vector<AbstractInventoryScreen::SlotRect> CraftingScreen::buildSlots() const {
    std::vector<SlotRect> slots;
    slots.reserve(46);
    // Result slot (Java CraftingTableContainer: x=124, y=35).
    slots.push_back({0, 0, 124, 35});
    // 3x3 crafting grid (x=30+col*18, y=17+row*18).
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 3; ++col)
            slots.push_back({1 + row * 3 + col, 0,
                             30 + col * SLOT_PITCH, 17 + row * SLOT_PITCH});
    // Player storage: unified 9-35 -> window 10-36 (y = 84..120).
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 9; ++col)
            slots.push_back({10 + row * 9 + col, 0,
                             8 + col * SLOT_PITCH, 84 + row * SLOT_PITCH});
    // Hotbar: unified 0-8 -> window 37-45 (y = 142).
    for (int i = 0; i < 9; ++i)
        slots.push_back({37 + i, 0, 8 + i * SLOT_PITCH, 142});
    return slots;
}

inventory::ItemStack CraftingScreen::getSlotStack(int slotIndex) const {
    if (slotIndex == 0) return result_;
    if (slotIndex >= 1 && slotIndex <= 9) return grid_[slotIndex - 1];
    if (slotIndex >= 10 && slotIndex <= 36)
        return inventory_->getSlotByIndex(9 + (slotIndex - 10));
    if (slotIndex >= 37 && slotIndex <= 45)
        return inventory_->getSlotByIndex(slotIndex - 37);
    return inventory::ItemStack();
}

void CraftingScreen::quickMoveSlot(int slotIndex) {
    if (slotIndex <= 0 || slotIndex >= 46) return; // result slot: no quick-move
    const inventory::ItemStack stack = getSlotStack(slotIndex);
    if (stack.isEmpty()) return;
    if (slotIndex <= 9) {
        // Grid -> player inventory (storage + hotbar).
        const auto leftover = moveStackToSlots(stack, 10, 46);
        setSlotStack(slotIndex, leftover);
        syncSlot(slotIndex);
        return;
    }
    // Player inventory -> first empty crafting-grid slot. Java uses
    // RecipeFinder to auto-arrange a matching recipe; a plain first-empty
    // placement is the basic equivalent.
    for (int g = 1; g <= 9; ++g) {
        if (!getSlotStack(g).isEmpty()) continue;
        setSlotStack(g, stack);
        syncSlot(g);
        setSlotStack(slotIndex, inventory::ItemStack());
        syncSlot(slotIndex);
        return;
    }
}

bool CraftingScreen::canDragInsertSlot(int slotIndex) const {
    return slotIndex >= 1; // slot 0 is the result — output only
}

void CraftingScreen::setSlotStack(int slotIndex,
                                  const inventory::ItemStack& stack) {
    if (slotIndex >= 1 && slotIndex <= 9) {
        grid_[slotIndex - 1] = stack;
        // Predict the result locally so it appears the same frame the grid
        // changes — the server's CraftingResult update arrives a tick or
        // two later and simply confirms the same recipe. matchCrafting is
        // memoized, so repeat grid states cost a hash lookup.
        const world::CraftingMatch match = world::RecipeManager::matchCrafting(grid_);
        result_ = match.valid ? match.result : inventory::ItemStack();
        return;
    }
    if (slotIndex >= 10 && slotIndex <= 36) {
        inventory_->setSlotByIndex(9 + (slotIndex - 10), stack);
        return;
    }
    if (slotIndex >= 37 && slotIndex <= 45)
        inventory_->setSlotByIndex(slotIndex - 37, stack);
}

bool CraftingScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (dragActive_) return true; // a quick-craft drag is armed
    const int viewIndex = slotAt(mouseX, mouseY);
    if (viewIndex >= 0 && viewIndex < static_cast<int>(slots_.size()) &&
        slots_[viewIndex].slotIndex == 0) {
        if (onSlotClick_) {
            // Java protocol: the result slot is a normal ClickWindow — the
            // server crafts and resyncs the grid/result/carried stacks.
            onSlotClick_(0, button == 1 ? 1 : 0, 0, cursorStack_);
            return true;
        }
        craft();
        return true;
    }
    return AbstractInventoryScreen::mouseClicked(mouseX, mouseY, button);
}

bool CraftingScreen::keyPressed(int key) {
    if (key == GLFW_KEY_E || key == GLFW_KEY_ESCAPE) {
        // Return the carried stack to the player inventory like Java's
        // container close does, instead of dropping it on the floor here.
        if (!cursorStack_.isEmpty() && onCloseCursor_) {
            onCloseCursor_(cursorStack_);
            cursorStack_ = inventory::ItemStack();
        }
        if (onClose_) onClose_();
        return true;
    }
    // Number key on the result slot crafts into that hotbar slot (Java
    // ResultSlot.onSwapCraft). The generic SWAP path would copy result_
    // into the hotbar without consuming the grid — an item dupe. Only
    // the private protocol needs this; the Java protocol sends ClickWindow
    // SWAP and the server runs the real craft.
    if (!onSlotClick_ && cursorStack_.isEmpty() &&
        hoveredViewIndex_ >= 0 &&
        hoveredViewIndex_ < static_cast<int>(slots_.size()) &&
        slots_[hoveredViewIndex_].slotIndex == 0 &&
        key >= GLFW_KEY_1 && key <= GLFW_KEY_9) {
        craftToSlot(37 + (key - GLFW_KEY_1));
        return true;
    }
    return AbstractInventoryScreen::keyPressed(key);
}

void CraftingScreen::craftToSlot(int slotIndex) {
    if (result_.isEmpty()) return;
    const world::CraftingMatch match = world::RecipeManager::matchCrafting(grid_);
    if (!match.valid || match.result.item != result_.item) return;

    // The hotbar slot must be empty or hold the same item with room for
    // the whole result — same constraint as the cursor in craft().
    const inventory::ItemStack target = getSlotStack(slotIndex);
    if (!target.isEmpty() &&
        (target.item != match.result.item ||
         !inventory::itemStackDataEqual(target, match.result) ||
         target.count + match.result.count > target.getMaxCount())) {
        return;
    }

    if (const auto* def = inventory::ItemRegistry::byId(match.result.item))
        stat::record("crafted", def->identifier, match.result.count);

    for (int i = 0; i < 9; ++i) {
        if (!match.consume[i] || grid_[i].isEmpty()) continue;
        const int remaining = grid_[i].count - match.consume[i];
        if (remaining > 0) grid_[i].count = remaining;
        else grid_[i] = inventory::ItemStack();
    }
    const world::CraftingMatch next = world::RecipeManager::matchCrafting(grid_);
    result_ = next.valid ? next.result : inventory::ItemStack();

    const inventory::ItemStack give = target.isEmpty()
        ? match.result
        : inventory::itemStackWithCount(
              target, target.count + match.result.count);
    setSlotStack(slotIndex, give);
    syncSlot(slotIndex);

    // CraftResult goes first: the server consumes its pre-craft grid copy,
    // then the slot updates below mirror the same post-craft state. The
    // carried stack is empty — nothing lands on the cursor.
    if (onCraft_) onCraft_(inventory::ItemStack{});
    for (int i = 0; i < 9; ++i) {
        if (match.consume[i] && onSlotChanged_)
            onSlotChanged_(i + 1, grid_[i]);
    }
}

void CraftingScreen::craft() {
    if (result_.isEmpty()) return;
    // The cursor must be empty or hold the same item with room for the
    // whole result stack (Java's CraftingResultSlot.onTakeItem).
    if (!cursorStack_.isEmpty() &&
        (cursorStack_.item != result_.item ||
         cursorStack_.count + result_.count > cursorStack_.getMaxCount())) {
        return;
    }
    const world::CraftingMatch match = world::RecipeManager::matchCrafting(grid_);
    if (!match.valid || match.result.item != result_.item) return;

    // Java StatType.CRAFTED counts result items (stack size) per craft.
    if (const auto* def = inventory::ItemRegistry::byId(match.result.item))
        stat::record("crafted", def->identifier, match.result.count);

    // Java: the result can only be picked up if it stacks onto the
    // cursor — different item/NBT on the cursor rejects the craft.
    if (!cursorStack_.isEmpty() &&
        !inventory::itemStackDataEqual(cursorStack_, match.result))
        return;
    inventory::ItemStack carried = cursorStack_.isEmpty()
        ? match.result
        : inventory::itemStackWithCount(
              cursorStack_, cursorStack_.count + match.result.count);
    for (int i = 0; i < 9; ++i) {
        if (!match.consume[i] || grid_[i].isEmpty()) continue;
        const int remaining = grid_[i].count - match.consume[i];
        if (remaining > 0) grid_[i].count = remaining;
        else grid_[i] = inventory::ItemStack();
    }
    const world::CraftingMatch next = world::RecipeManager::matchCrafting(grid_);
    result_ = next.valid ? next.result : inventory::ItemStack();
    cursorStack_ = carried;

    // CraftResult goes first: the server consumes its pre-craft grid copy,
    // then the slot updates below mirror the same post-craft state.
    if (onCraft_) onCraft_(carried);
    for (int i = 0; i < 9; ++i) {
        if (match.consume[i] && onSlotChanged_)
            onSlotChanged_(i + 1, grid_[i]);
    }
}

} // namespace Client::Gui::Screens::InGame
