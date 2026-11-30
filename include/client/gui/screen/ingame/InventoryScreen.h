#pragma once

#include "client/gui/screen/ingame/AbstractInventoryScreen.h"

namespace Client::Gui::Screens::InGame {

// Mirrors net.minecraft.client.gui.screen.ingame.InventoryScreen.
// Survival inventory: armor column, off-hand, 27 storage slots, hotbar.
class InventoryScreen final : public AbstractInventoryScreen {
public:
    InventoryScreen(std::shared_ptr<inventory::PlayerInventory> inventory,
                    SlotChangedCallback onSlotChanged,
                    CloseCallback onClose,
                    SlotClickCallback onSlotClick = {},
                    DropStackCallback onDropStack = {});

protected:
    void drawBackground(const DrawContext& context) const override;
};

} // namespace Client::Gui::Screens::InGame
