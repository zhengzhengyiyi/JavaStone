#pragma once

#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "inventory/ItemStack.h"

#include <memory>
#include <vector>

namespace Client::Gui::Screens::InGame {

// Mirrors net.minecraft.client.gui.screen.ingame.FurnaceScreen.
// Window indices follow Java's FurnaceContainer: 0 = input, 1 = fuel,
// 2 = output, 3..29 = player storage, 30..38 = hotbar. Furnace progress
// arrives via container property updates (lit/cook time pairs).
class FurnaceScreen final : public AbstractInventoryScreen {
public:
    using FurnaceItems = std::vector<inventory::ItemStack>;

    FurnaceScreen(std::string title,
                  std::shared_ptr<inventory::PlayerInventory> inventory,
                  FurnaceItems furnaceItems,
                  SlotChangedCallback onSlotChanged,
                  CloseCallback onClose,
                  SlotClickCallback onSlotClick = {},
                  DropStackCallback onDropStack = {},
                  std::string textureName = "furnace.png");

    const FurnaceItems& furnaceItems() const { return furnaceItems_; }
    void setFurnaceItems(const FurnaceItems& items) { furnaceItems_ = items; }

    void setWindowStack(int windowIndex, const inventory::ItemStack& stack) {
        setSlotStack(windowIndex, stack);
    }

    // Java ContainerPropertyDelegate properties 0-3:
    // 0 = lit-time-remaining, 1 = lit-total-time,
    // 2 = cook-time-remaining, 3 = cook-total-time.
    void setProperty(int propertyId, int value);

protected:
    void drawBackground(const DrawContext& context) const override;
    std::vector<SlotRect> buildSlots() const override;
    int panelHeight() const override { return 166; }
    bool hasArmorSlots() const override { return false; }
    bool hasPlayerModel() const override { return false; }
    int hotbarWindowIndex(int hotbar) const override { return 30 + hotbar; }

    inventory::ItemStack getSlotStack(int slotIndex) const override;
    void setSlotStack(int slotIndex,
                      const inventory::ItemStack& stack) override;
    void quickMoveSlot(int slotIndex) override;
    // Slot 2 is the furnace result — output only, rejects drag inserts.
    bool canDragInsertSlot(int slotIndex) const override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;

private:
    bool isBurning() const { return properties_[0] > 0; }
    int fuelProgress() const;
    int cookProgress() const;

    FurnaceItems furnaceItems_;
    int properties_[4] = {0, 0, 0, 0};
    std::string textureName_;
};

} // namespace Client::Gui::Screens::InGame
