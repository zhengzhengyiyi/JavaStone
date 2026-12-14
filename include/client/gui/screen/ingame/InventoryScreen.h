#pragma once

#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "inventory/ItemStack.h"

#include <array>

namespace Client::Gui::Screens::InGame {

// Mirrors net.minecraft.client.gui.screen.ingame.InventoryScreen.
// Survival inventory: 2x2 crafting grid + result (Java protocol only),
// armor column, off-hand, 27 storage slots, hotbar.
class InventoryScreen final : public AbstractInventoryScreen {
public:
    // Backing store for the player container's crafting grid. Java keeps it
    // inside PlayerContainer so contents survive screen close/reopen; the
    // host owns one instance and hands it to every InventoryScreen.
    struct CraftState {
        inventory::ItemStack result;
        std::array<inventory::ItemStack, 4> grid;
    };

    using CraftDoneCallback = std::function<void(const std::string& recipeId)>;

    InventoryScreen(std::shared_ptr<inventory::PlayerInventory> inventory,
                    SlotChangedCallback onSlotChanged,
                    CloseCallback onClose,
                    SlotClickCallback onSlotClick = {},
                    DropStackCallback onDropStack = {},
                    CraftState* craftState = nullptr,
                    CraftDoneCallback onCraftDone = {});

protected:
    void drawBackground(const DrawContext& context) const override;
    std::vector<SlotRect> buildSlots() const override;
    inventory::ItemStack getSlotStack(int slotIndex) const override;
    void setSlotStack(int slotIndex,
                      const inventory::ItemStack& stack) override;
    void quickMoveSlot(int slotIndex) override;
    // Pseudo slot 41 is the 2x2 result; armor slots only accept their
    // armor piece (same rule activateSlot enforces).
    bool canDragInsertSlot(int slotIndex) const override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool keyPressed(int key) override;

private:
    // Private-protocol crafting: consumes the 2x2 grid locally and puts the
    // result on the cursor (grid slots sync via onSlotChanged_).
    void craft();
    // Number-key on the result slot crafts into that hotbar slot
    // (Java ResultSlot.onSwapCraft) — the generic SWAP path would copy
    // the result without consuming the grid.
    void craftToSlot(int slotIndex);

    CraftState* craftState_ = nullptr;
    CraftDoneCallback onCraftDone_;
};

} // namespace Client::Gui::Screens::InGame
