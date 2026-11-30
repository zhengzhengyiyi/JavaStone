#include "client/gui/screen/ingame/InventoryScreen.h"

namespace Client::Gui::Screens::InGame {

InventoryScreen::InventoryScreen(std::shared_ptr<inventory::PlayerInventory> inventory,
                                 SlotChangedCallback onSlotChanged,
                                 CloseCallback onClose,
                                 SlotClickCallback onSlotClick,
                                 DropStackCallback onDropStack)
    : AbstractInventoryScreen("Crafting", std::move(inventory),
                              std::move(onSlotChanged), std::move(onClose),
                              false, std::move(onSlotClick),
                              std::move(onDropStack)) {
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
