#pragma once

#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "inventory/ItemStack.h"

#include <memory>
#include <vector>

namespace Client::Gui::Screens::InGame {

// Mirrors net.minecraft.client.gui.screen.ingame.GenericContainerScreen.
// Container slots occupy window indices 0..containerSlots-1 (laid out in a
// 9-wide grid), followed by the player's 27 storage slots and 9 hotbar
// slots — the same ordering Java uses for container windows.
class ChestScreen final : public AbstractInventoryScreen {
public:
    using ChestItems = std::vector<inventory::ItemStack>;

    ChestScreen(std::string title,
                std::shared_ptr<inventory::PlayerInventory> inventory,
                ChestItems chestItems,
                SlotChangedCallback onSlotChanged,
                CloseCallback onClose,
                int containerSlots = 27,
                SlotClickCallback onSlotClick = {},
                DropStackCallback onDropStack = {});

    // Live chest contents (server is authoritative; local edits mirror them).
    const ChestItems& chestItems() const { return chestItems_; }
    void setChestItems(const ChestItems& items) { chestItems_ = items; }

    int containerSlots() const { return containerSlots_; }

    // Write a server-synced stack into a window slot (container slot or
    // player-inventory portion of the window).
    void setWindowStack(int windowIndex, const inventory::ItemStack& stack) {
        setSlotStack(windowIndex, stack);
    }

protected:
    void drawBackground(const DrawContext& context) const override;
    std::vector<SlotRect> buildSlots() const override;
    int panelHeight() const override { return 114 + containerRows_ * 18; }
    bool hasArmorSlots() const override { return false; }
    bool autoEquipOnClick() const override { return false; }
    bool hasPlayerModel() const override { return false; }
    int hotbarWindowIndex(int hotbar) const override {
        return containerSlots_ + 27 + hotbar;
    }

    inventory::ItemStack getSlotStack(int slotIndex) const override;
    void setSlotStack(int slotIndex,
                      const inventory::ItemStack& stack) override;
    void quickMoveSlot(int slotIndex) override;

private:
    ChestItems chestItems_;
    int containerSlots_ = 27;
    int containerRows_ = 3;
};

} // namespace Client::Gui::Screens::InGame
