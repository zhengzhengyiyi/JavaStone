#pragma once

#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "inventory/ItemStack.h"

#include <memory>
#include <vector>

namespace Client::Gui::Screens::InGame {

// Mirrors net.minecraft.client.gui.screen.ingame.BrewingStandScreen.
// Container slots (server order): 0 = ingredient, 1-3 = potion inputs,
// 4 = blaze-powder fuel; 5..31 = player storage, 32..40 = hotbar.
// Brew progress arrives via container property updates
// (0 = brewTime, 1 = fuel).
class BrewingStandScreen final : public AbstractInventoryScreen {
public:
    using BrewingItems = std::vector<inventory::ItemStack>;

    BrewingStandScreen(std::string title,
                       std::shared_ptr<inventory::PlayerInventory> inventory,
                       BrewingItems brewingItems,
                       SlotChangedCallback onSlotChanged,
                       CloseCallback onClose,
                       SlotClickCallback onSlotClick = {},
                       DropStackCallback onDropStack = {});

    const BrewingItems& brewingItems() const { return brewingItems_; }
    void setBrewingItems(const BrewingItems& items) { brewingItems_ = items; }

    void setWindowStack(int windowIndex, const inventory::ItemStack& stack) {
        setSlotStack(windowIndex, stack);
    }

    // Container properties: 0 = brewTime (0..400), 1 = fuel count.
    void setProperty(int propertyId, int value);

protected:
    void drawBackground(const DrawContext& context) const override;
    std::vector<SlotRect> buildSlots() const override;
    int panelHeight() const override { return 166; }
    bool hasArmorSlots() const override { return false; }
    bool hasPlayerModel() const override { return false; }
    int hotbarWindowIndex(int hotbar) const override { return 32 + hotbar; }

    inventory::ItemStack getSlotStack(int slotIndex) const override;
    void setSlotStack(int slotIndex,
                      const inventory::ItemStack& stack) override;
    void quickMoveSlot(int slotIndex) override;

private:
    BrewingItems brewingItems_;
    int properties_[2] = {0, 0};
};

} // namespace Client::Gui::Screens::InGame
