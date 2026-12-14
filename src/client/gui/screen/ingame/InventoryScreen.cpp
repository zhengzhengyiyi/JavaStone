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
                                 CraftState* craftState,
                                 CraftDoneCallback onCraftDone)
    : AbstractInventoryScreen("Crafting", std::move(inventory),
                              std::move(onSlotChanged), std::move(onClose),
                              false, std::move(onSlotClick),
                              std::move(onDropStack)),
      craftState_(craftState),
      onCraftDone_(std::move(onCraftDone)) {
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

bool InventoryScreen::canDragInsertSlot(int slotIndex) const {
    if (slotIndex < 0 || slotIndex == CRAFT_RESULT_INDEX) return false;
    // Armor slots only accept their matching armor piece — the same rule
    // activateSlot enforces for single clicks.
    const int armorIdx = slotIndex - inventory::PlayerInventory::ARMOR_BASE;
    if (hasArmorSlots() && armorIdx >= 0 &&
        armorIdx < inventory::PlayerInventory::ARMOR_SIZE &&
        !cursorStack_.isEmpty()) {
        return armorSlotForItemId(cursorStack_.item) == armorIdx;
    }
    return true;
}

void InventoryScreen::quickMoveSlot(int slotIndex) {
    if (!craftState_) return;
    // Armor/offhand equipment branches come first, like Java's
    // PlayerScreenHandler.transferSlot.
    if (quickMoveEquipment(slotIndex)) return;
    // Result slot crafts via normal click.
    if (slotIndex == CRAFT_RESULT_INDEX) return;
    if (slotIndex >= CRAFT_GRID_BASE && slotIndex < CRAFT_GRID_BASE + 4) {
        // Craft grid -> main inventory + hotbar (unified 0-35).
        const inventory::ItemStack stack = getSlotStack(slotIndex);
        if (stack.isEmpty()) return;
        const auto leftover = moveStackToSlots(stack, 0, 36);
        setSlotStack(slotIndex, leftover);
        syncSlot(slotIndex);
        return;
    }
    // Armor (36-39) / offhand (40) have no other quick-move target.
    if (slotIndex >= 36) return;
    const inventory::ItemStack stack = getSlotStack(slotIndex);
    if (stack.isEmpty()) return;
    // Java: hotbar <-> main inventory on shift-click.
    const bool fromHotbar =
        slotIndex < inventory::PlayerInventory::HOTBAR_SIZE;
    const auto leftover = fromHotbar
        ? moveStackToSlots(stack, 9, 36)
        : moveStackToSlots(stack, 0, 9);
    setSlotStack(slotIndex, leftover);
    syncSlot(slotIndex);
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
        const int remaining =
            slot.count - match.consume[(g / 2) * 3 + (g % 2)];
        if (remaining > 0) slot.count = remaining;
        else slot = inventory::ItemStack();
        syncSlot(CRAFT_GRID_BASE + g);
    }
    // Java: taking the result unlocks the recipe (recipe_unlocked
    // advancement trigger) — the private protocol is fully client-side
    // for 2x2 crafts, so report the recipe id to the server.
    if (onCraftDone_) onCraftDone_(match.recipeId);
}

bool InventoryScreen::keyPressed(int key) {
    // Number key on the result slot crafts into that hotbar slot (Java
    // ResultSlot.onSwapCraft). The generic SWAP path would copy the result
    // into the hotbar without consuming the 2x2 grid — an item dupe.
    // Only the private protocol needs this; the Java protocol sends
    // ClickWindow SWAP and the server runs the real craft.
    if (!onSlotClick_ && craftState_ && cursorStack_.isEmpty() &&
        hoveredViewIndex_ >= 0 &&
        hoveredViewIndex_ < static_cast<int>(slots_.size()) &&
        slots_[hoveredViewIndex_].slotIndex == CRAFT_RESULT_INDEX &&
        key >= GLFW_KEY_1 && key <= GLFW_KEY_9) {
        craftToSlot(key - GLFW_KEY_1);
        return true;
    }
    return AbstractInventoryScreen::keyPressed(key);
}

void InventoryScreen::craftToSlot(int slotIndex) {
    if (!craftState_ || craftState_->result.isEmpty()) return;
    const world::CraftingMatch match =
        world::RecipeManager::matchCrafting2x2(craftState_->grid);
    if (!match.valid || match.result.item != craftState_->result.item) return;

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

    // Consume one item per used grid slot; consume[] is in the padded 3x3
    // space — grid slot g maps to (g/2)*3 + (g%2).
    for (int g = 0; g < 4; ++g) {
        if (!match.consume[(g / 2) * 3 + (g % 2)] ||
            craftState_->grid[static_cast<std::size_t>(g)].isEmpty()) continue;
        auto& slot = craftState_->grid[static_cast<std::size_t>(g)];
        const int remaining =
            slot.count - match.consume[(g / 2) * 3 + (g % 2)];
        if (remaining > 0) slot.count = remaining;
        else slot = inventory::ItemStack();
        syncSlot(CRAFT_GRID_BASE + g);
    }
    const world::CraftingMatch next =
        world::RecipeManager::matchCrafting2x2(craftState_->grid);
    craftState_->result = next.valid ? next.result : inventory::ItemStack();

    const inventory::ItemStack give = target.isEmpty()
        ? match.result
        : inventory::itemStackWithCount(
              target, target.count + match.result.count);
    setSlotStack(slotIndex, give);
    syncSlot(slotIndex);

    // Java: taking the result unlocks the recipe — report the recipe id.
    if (onCraftDone_) onCraftDone_(match.recipeId);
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
