#include "client/gui/screen/ingame/HopperScreen.h"

#include <algorithm>

namespace Client::Gui::Screens::InGame {

namespace {
constexpr int SLOT_PITCH = 18;
constexpr int kContainerSlots = 5;
} // namespace

void HopperScreen::drawBackground(const DrawContext& context) const {
    if (!context.image) return;
    context.image("minecraft/textures/gui/container/hopper.png",
                  panelX_, panelY_, panelW_ * scale_, panelHeight() * scale_,
                  0, 0, 176, 133, 176, 133, 0xffffffffu);
}

HopperScreen::HopperScreen(std::string title,
                           std::shared_ptr<inventory::PlayerInventory> inventory,
                           HopperItems hopperItems,
                           SlotChangedCallback onSlotChanged,
                           CloseCallback onClose,
                           SlotClickCallback onSlotClick,
                           DropStackCallback onDropStack)
    : AbstractInventoryScreen(std::move(title), std::move(inventory),
                              std::move(onSlotChanged), std::move(onClose),
                              false, std::move(onSlotClick),
                              std::move(onDropStack)),
      hopperItems_(std::move(hopperItems)) {
    hopperItems_.resize(kContainerSlots);
}

std::vector<AbstractInventoryScreen::SlotRect> HopperScreen::buildSlots() const {
    std::vector<SlotRect> slots;
    slots.reserve(kContainerSlots + 36);
    // Java HopperContainer: 5 slots at (44 + 18*j, 20).
    for (int i = 0; i < kContainerSlots; ++i)
        slots.push_back({i, 0, 44 + i * SLOT_PITCH, 20});
    // Player storage: 3 rows of 9 at y = 51 + 18*row (Java addSlot loop).
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 9; ++col)
            slots.push_back({kContainerSlots + row * 9 + col, 0,
                             8 + col * SLOT_PITCH, 51 + row * SLOT_PITCH});
    // Hotbar at y = 109.
    for (int i = 0; i < 9; ++i)
        slots.push_back({kContainerSlots + 27 + i, 0,
                         8 + i * SLOT_PITCH, 109});
    return slots;
}

inventory::ItemStack HopperScreen::getSlotStack(int slotIndex) const {
    if (slotIndex >= 0 && slotIndex < kContainerSlots)
        return hopperItems_[static_cast<std::size_t>(slotIndex)];
    if (slotIndex >= kContainerSlots && slotIndex < kContainerSlots + 27)
        return inventory_->getSlotByIndex(9 + (slotIndex - kContainerSlots));
    if (slotIndex >= kContainerSlots + 27 && slotIndex < kContainerSlots + 36)
        return inventory_->getSlotByIndex(slotIndex - kContainerSlots - 27);
    return inventory::ItemStack();
}

void HopperScreen::quickMoveSlot(int slotIndex) {
    if (slotIndex < 0) return;
    const inventory::ItemStack stack = getSlotStack(slotIndex);
    if (stack.isEmpty()) return;
    // Java HopperContainer.transferSlot: container slots go to the player
    // inventory, player slots go to the hopper.
    const auto leftover = slotIndex < kContainerSlots
        ? moveStackToSlots(stack, kContainerSlots, kContainerSlots + 36)
        : moveStackToSlots(stack, 0, kContainerSlots);
    setSlotStack(slotIndex, leftover);
    syncSlot(slotIndex);
}

void HopperScreen::setSlotStack(int slotIndex,
                                const inventory::ItemStack& stack) {
    if (slotIndex >= 0 && slotIndex < kContainerSlots) {
        hopperItems_[static_cast<std::size_t>(slotIndex)] = stack;
        return;
    }
    if (slotIndex >= kContainerSlots && slotIndex < kContainerSlots + 27) {
        inventory_->setSlotByIndex(9 + (slotIndex - kContainerSlots), stack);
        return;
    }
    if (slotIndex >= kContainerSlots + 27 && slotIndex < kContainerSlots + 36)
        inventory_->setSlotByIndex(slotIndex - kContainerSlots - 27, stack);
}

} // namespace Client::Gui::Screens::InGame
