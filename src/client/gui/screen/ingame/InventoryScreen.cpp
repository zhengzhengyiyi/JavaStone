#include "client/gui/screen/ingame/InventoryScreen.h"

#include "inventory/ItemRegistry.h"
#include "render/Window.h"
#include "stat/Stats.h"
#include "world/RecipeManager.h"

#include <GLFW/glfw3.h>

namespace Client::Gui::Screens::InGame {

namespace {
// Pseudo internal indices for the player container's 2x2 crafting grid,
// appended after the unified player range (SLOT_COUNT == 41):
// 41 = result (Java window slot 0), 42-45 = grid (Java slots 1-4).
constexpr int CRAFT_RESULT_INDEX = 41;
constexpr int CRAFT_GRID_BASE = 42;
} // namespace

InventoryScreen::InventoryScreen(std::shared_ptr<inventory::PlayerInventory> inventory,
                                 SlotChangedCallback onSlotChanged,
                                 CloseCallback onClose,
                                 SlotClickCallback onSlotClick,
                                 DropStackCallback onDropStack,
                                 CraftState* craftState)
    : AbstractInventoryScreen("Crafting", std::move(inventory),
                              std::move(onSlotChanged), std::move(onClose),
                              false, std::move(onSlotClick),
                              std::move(onDropStack)),
      craftState_(craftState) {
}

std::vector<AbstractInventoryScreen::SlotRect> InventoryScreen::buildSlots() const {
    std::vector<SlotRect> slots = AbstractInventoryScreen::buildSlots();
    if (!craftState_) return slots;
    // Java PlayerContainer: result slot at (154, 28); the 2x2 grid sits at
    // (98 + col*18, 18 + row*18) — grid index g maps to col = g%2, row = g/2.
    slots.push_back({CRAFT_RESULT_INDEX, 0, 154, 28});
    for (int g = 0; g < 4; ++g) {
        slots.push_back({CRAFT_GRID_BASE + g, 0,
                         98 + (g % 2) * 18, 18 + (g / 2) * 18});
    }
    return slots;
}

inventory::ItemStack InventoryScreen::getSlotStack(int slotIndex) const {
    if (craftState_) {
        if (slotIndex == CRAFT_RESULT_INDEX) return craftState_->result;
        if (slotIndex >= CRAFT_GRID_BASE && slotIndex < CRAFT_GRID_BASE + 4)
            return craftState_->grid[slotIndex - CRAFT_GRID_BASE];
    }
    return AbstractInventoryScreen::getSlotStack(slotIndex);
}

void InventoryScreen::setSlotStack(int slotIndex,
                                   const inventory::ItemStack& stack) {
    if (craftState_) {
        if (slotIndex == CRAFT_RESULT_INDEX) {
            craftState_->result = stack;
            return;
        }
        if (slotIndex >= CRAFT_GRID_BASE && slotIndex < CRAFT_GRID_BASE + 4) {
            craftState_->grid[slotIndex - CRAFT_GRID_BASE] = stack;
            // Predict the result locally (memoized matchCrafting2x2) so it
            // appears the same frame; the server's result update confirms.
            const world::CraftingMatch match =
                world::RecipeManager::matchCrafting2x2(craftState_->grid);
            craftState_->result = match.valid ? match.result : inventory::ItemStack();
            return;
        }
    }
    AbstractInventoryScreen::setSlotStack(slotIndex, stack);
}

bool InventoryScreen::mouseClicked(double mouseX, double mouseY, int button) {
    // The result slot is not a normal slot: Java sends ClickWindow and the
    // server crafts; the private protocol crafts locally like
    // CraftingScreen::craft(). Either way, no local pickup prediction.
    if (craftState_) {
        const int viewIndex = slotAt(mouseX, mouseY);
        if (viewIndex >= 0 && viewIndex < static_cast<int>(slots_.size()) &&
            slots_[viewIndex].slotIndex == CRAFT_RESULT_INDEX) {
            if (onSlotClick_) {
                int actionType = 0;
                int clickButton = button;
                if (button == 2) {
                    actionType = 3; // CLONE
                    clickButton = 0;
                } else if (Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_SHIFT) ||
                           Render::Window::isKeyDownGlobal(GLFW_KEY_RIGHT_SHIFT)) {
                    actionType = 1; // QUICK_MOVE
                    clickButton = 0;
                }
                onSlotClick_(CRAFT_RESULT_INDEX, clickButton, actionType, cursorStack_);
            } else {
                craft();
            }
            return true;
        }
    }
    return AbstractInventoryScreen::mouseClicked(mouseX, mouseY, button);
}

void InventoryScreen::quickMoveSlot(int slotIndex) {
    if (!craftState_) return;
    // Result slot crafts via normal click.
    if (slotIndex == CRAFT_RESULT_INDEX) return;
    if (slotIndex >= CRAFT_GRID_BASE && slotIndex < CRAFT_GRID_BASE + 4) {
        // Craft grid -> main inventory (hotbar 0-8 + storage 9-35).
        const inventory::ItemStack stack = getSlotStack(slotIndex);
        if (stack.isEmpty()) return;
        const auto leftover = moveStackToSlots(stack, 0, 36);
        setSlotStack(slotIndex, leftover);
        syncSlot(slotIndex);
        return;
    }
    // Armor (36-39) / offhand (40) have no quick-move target.
    if (slotIndex >= 36) return;
    // Main inventory -> first empty craft-grid slot.
    const inventory::ItemStack stack = getSlotStack(slotIndex);
    if (stack.isEmpty()) return;
    for (int g = CRAFT_GRID_BASE; g < CRAFT_GRID_BASE + 4; ++g) {
        if (!getSlotStack(g).isEmpty()) continue;
        setSlotStack(g, stack);
        syncSlot(g);
        setSlotStack(slotIndex, inventory::ItemStack());
        syncSlot(slotIndex);
        return;
    }
}

void InventoryScreen::craft() {
    if (!craftState_ || craftState_->result.isEmpty()) return;
    // Same cursor rules as CraftingScreen::craft / Java's CraftingResultSlot.
    if (!cursorStack_.isEmpty() &&
        (cursorStack_.item != craftState_->result.item ||
         cursorStack_.count + craftState_->result.count > cursorStack_.getMaxCount())) {
        return;
    }
    const world::CraftingMatch match =
        world::RecipeManager::matchCrafting2x2(craftState_->grid);
    if (!match.valid || match.result.item != craftState_->result.item) return;

    if (const auto* def = inventory::ItemRegistry::byId(match.result.item))
        stat::record("crafted", def->identifier, match.result.count);

    // Java: the result can only be picked up if it stacks onto the
    // cursor — different item/NBT on the cursor rejects the craft.
    if (!cursorStack_.isEmpty() &&
        !inventory::itemStackDataEqual(cursorStack_, match.result))
        return;
    cursorStack_ = cursorStack_.isEmpty()
        ? match.result
        : inventory::itemStackWithCount(
              cursorStack_, cursorStack_.count + match.result.count);
    // Consume one item per used grid slot; consume[] is in the padded 3x3
    // space — grid slot g maps to (g/2)*3 + (g%2).
    for (int g = 0; g < 4; ++g) {
        if (!match.consume[(g / 2) * 3 + (g % 2)] ||
            craftState_->grid[static_cast<std::size_t>(g)].isEmpty()) continue;
        auto& slot = craftState_->grid[static_cast<std::size_t>(g)];
        if (slot.count > 1) --slot.count;
        else slot = inventory::ItemStack();
        syncSlot(CRAFT_GRID_BASE + g);
    }
}

void InventoryScreen::drawBackground(const DrawContext& context) const {
    // Like Java's InventoryScreen.drawBackground: blit the (0,0,176,166)
    // region of inventory.png over the whole panel.
    if (!context.image) return;
    context.image("minecraft/textures/gui/container/inventory.png",
                  panelX_, panelY_, panelW_ * scale_, panelHeight() * scale_,
                  0, 0, 176, 166, 256, 256, 0xffffffffu);
}

} // namespace Client::Gui::Screens::InGame
