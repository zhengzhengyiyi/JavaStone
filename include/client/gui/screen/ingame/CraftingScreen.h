#pragma once

#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "inventory/ItemStack.h"

#include <array>
#include <memory>
#include <string>

namespace Client::Gui::Screens::InGame {

// Mirrors net.minecraft.client.gui.screen.ingame.CraftingTableScreen +
// CraftingTableContainer: result slot on top, a 3x3 crafting grid, then the
// player's storage and hotbar. Window indices follow the container:
// 0 = result, 1-9 = grid (row-major), 10-36 = player storage (unified
// 9-35), 37-45 = hotbar (unified 0-8).
class CraftingScreen final : public AbstractInventoryScreen {
public:
    using CraftCallback = std::function<void(const inventory::ItemStack&)>;
    // Fired with the cursor stack right before the screen closes so the
    // host can return held items to the player inventory (Java drops the
    // carried stack back on container close).
    using CloseCursorCallback = std::function<void(const inventory::ItemStack&)>;

    CraftingScreen(std::string title,
                   std::shared_ptr<inventory::PlayerInventory> inventory,
                   std::array<inventory::ItemStack, 9> grid,
                   inventory::ItemStack result,
                   SlotChangedCallback onSlotChanged,
                   CraftCallback onCraft,
                   CloseCursorCallback onCloseCursor,
                   CloseCallback onClose,
                   SlotClickCallback onSlotClick = {},
                   DropStackCallback onDropStack = {});

    const std::array<inventory::ItemStack, 9>& grid() const { return grid_; }
    void setResult(const inventory::ItemStack& stack) { result_ = stack; }
    void setCarried(const inventory::ItemStack& stack) { cursorStack_ = stack; }

    // Write a server-synced stack into a Java crafting-table window slot
    // (0 = result, 1-9 = grid, 10-36 = storage, 37-45 = hotbar).
    void setWindowStack(int windowIndex, const inventory::ItemStack& stack) {
        if (windowIndex == 0) {
            result_ = stack;
            return;
        }
        if (windowIndex >= 1 && windowIndex <= 45) setSlotStack(windowIndex, stack);
    }

protected:
    void drawBackground(const DrawContext& context) const override;
    std::vector<SlotRect> buildSlots() const override;
    int panelHeight() const override { return 166; }
    bool hasArmorSlots() const override { return false; }
    bool hasPlayerModel() const override { return false; }
    int hotbarWindowIndex(int hotbar) const override { return 37 + hotbar; }

    inventory::ItemStack getSlotStack(int slotIndex) const override;
    void setSlotStack(int slotIndex,
                      const inventory::ItemStack& stack) override;
    void quickMoveSlot(int slotIndex) override;
    // Slot 0 is the crafting result — it only gives, never accepts drag.
    bool canDragInsertSlot(int slotIndex) const override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool keyPressed(int key) override;

private:
    // Clicking the result slot crafts one item (Java CraftingResultSlot).
    void craft();
    // Number-key on the result slot crafts into that hotbar slot
    // (Java ResultSlot.onSwapCraft) — the generic SWAP path would copy
    // the result without consuming the grid.
    void craftToSlot(int slotIndex);

    std::array<inventory::ItemStack, 9> grid_{};
    inventory::ItemStack result_;
    CraftCallback onCraft_;
    CloseCursorCallback onCloseCursor_;
};

} // namespace Client::Gui::Screens::InGame
