#pragma once

#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "inventory/ItemStack.h"

#include <memory>
#include <vector>

namespace Client::Gui::Screens::InGame {

// Mirrors net.minecraft.client.gui.screen.ingame.HopperScreen /
// HopperContainer: a single row of 5 container slots at (44+18j, 20),
// then the player's 27 storage slots (y=51) and 9 hotbar slots
// (y=109) — window indices 0-4 container, 5-31 storage, 32-40 hotbar.
class HopperScreen final : public AbstractInventoryScreen {
public:
    using HopperItems = std::vector<inventory::ItemStack>;

    HopperScreen(std::string title,
                 std::shared_ptr<inventory::PlayerInventory> inventory,
                 HopperItems hopperItems,
                 SlotChangedCallback onSlotChanged,
                 CloseCallback onClose,
                 SlotClickCallback onSlotClick = {},
                 DropStackCallback onDropStack = {});

    const HopperItems& hopperItems() const { return hopperItems_; }
    void setHopperItems(const HopperItems& items) { hopperItems_ = items; }

    // Write a server-synced stack into a window slot (container slot or
    // player-inventory portion of the window).
    void setWindowStack(int windowIndex, const inventory::ItemStack& stack) {
        setSlotStack(windowIndex, stack);
    }

protected:
    void drawBackground(const DrawContext& context) const override;
    std::vector<SlotRect> buildSlots() const override;
    int panelHeight() const override { return 133; }
    bool hasArmorSlots() const override { return false; }
    bool hasPlayerModel() const override { return false; }
    int hotbarWindowIndex(int hotbar) const override { return 32 + hotbar; }

    inventory::ItemStack getSlotStack(int slotIndex) const override;
    void setSlotStack(int slotIndex,
                      const inventory::ItemStack& stack) override;
    void quickMoveSlot(int slotIndex) override;

private:
    HopperItems hopperItems_;
};

} // namespace Client::Gui::Screens::InGame
