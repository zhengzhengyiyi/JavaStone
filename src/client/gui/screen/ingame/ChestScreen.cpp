#include "client/gui/screen/ingame/ChestScreen.h"

#include <algorithm>
#include <cstdio>

namespace Client::Gui::Screens::InGame {

namespace {
constexpr int SLOT_PITCH = 18;
} // namespace

void ChestScreen::drawBackground(const DrawContext& context) const {
    // Blit the generated generic_9xN container texture — its slot layout is
    // identical to buildSlots() (176 wide, 114 + rows*18 tall).
    if (!context.image) return;
    char path[96];
    std::snprintf(path, sizeof(path),
                  "minecraft/textures/gui/container/generic_9x%d.png",
                  containerRows_);
    context.image(path, panelX_, panelY_, panelW_ * scale_, panelHeight() * scale_,
                  0, 0, 176, 114 + containerRows_ * 18,
                  176, 114 + containerRows_ * 18, 0xffffffffu);
}

ChestScreen::ChestScreen(std::string title,
                         std::shared_ptr<inventory::PlayerInventory> inventory,
                         ChestItems chestItems,
                         SlotChangedCallback onSlotChanged,
                         CloseCallback onClose,
                         int containerSlots,
                         SlotClickCallback onSlotClick,
                         DropStackCallback onDropStack)
    : AbstractInventoryScreen(std::move(title), std::move(inventory),
                              std::move(onSlotChanged), std::move(onClose),
                              false, std::move(onSlotClick),
                              std::move(onDropStack)),
      chestItems_(std::move(chestItems)),
      containerSlots_(std::max(1, std::min(containerSlots, 54))),
      containerRows_((containerSlots_ + 8) / 9) {
    chestItems_.resize(static_cast<std::size_t>(containerSlots_));
}

std::vector<AbstractInventoryScreen::SlotRect> ChestScreen::buildSlots() const {
    std::vector<SlotRect> slots;
    slots.reserve(static_cast<std::size_t>(containerSlots_) + 36);
    // Container grid: 9 columns, containerRows_ rows (Java y = 18..).
    for (int row = 0; row < containerRows_; ++row)
        for (int col = 0; col < 9; ++col) {
            const int index = row * 9 + col;
            if (index >= containerSlots_) break;
            slots.push_back({index, 0,
                             8 + col * SLOT_PITCH, 18 + row * SLOT_PITCH});
        }
    // Player storage follows the container slots (unified 9-35).
    const int storageY = 18 + containerRows_ * SLOT_PITCH + 12;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 9; ++col)
            slots.push_back({containerSlots_ + row * 9 + col, 0,
                             8 + col * SLOT_PITCH, storageY + row * SLOT_PITCH});
    // Hotbar (y = storageY + 58, matching Java's 142 for 3-row chests).
    for (int i = 0; i < 9; ++i)
        slots.push_back({containerSlots_ + 27 + i, 0,
                         8 + i * SLOT_PITCH, storageY + 58});
    return slots;
}

inventory::ItemStack ChestScreen::getSlotStack(int slotIndex) const {
    if (slotIndex >= 0 && slotIndex < containerSlots_)
        return chestItems_[static_cast<std::size_t>(slotIndex)];
    if (slotIndex >= containerSlots_ && slotIndex < containerSlots_ + 27)
        return inventory_->getSlotByIndex(9 + (slotIndex - containerSlots_));
    if (slotIndex >= containerSlots_ + 27 && slotIndex < containerSlots_ + 36)
        return inventory_->getSlotByIndex(slotIndex - containerSlots_ - 27);
    return inventory::ItemStack();
}

void ChestScreen::quickMoveSlot(int slotIndex) {
    if (slotIndex < 0) return;
    const inventory::ItemStack stack = getSlotStack(slotIndex);
    if (stack.isEmpty()) return;
    // Java GenericContainerScreen quickMove: container slots go to the
    // player inventory, player slots go to the container.
    const auto leftover = slotIndex < containerSlots_
        ? moveStackToSlots(stack, containerSlots_, containerSlots_ + 36)
        : moveStackToSlots(stack, 0, containerSlots_);
    setSlotStack(slotIndex, leftover);
    syncSlot(slotIndex);
}

void ChestScreen::setSlotStack(int slotIndex,
                               const inventory::ItemStack& stack) {
    if (slotIndex >= 0 && slotIndex < containerSlots_) {
        chestItems_[static_cast<std::size_t>(slotIndex)] = stack;
        return;
    }
    if (slotIndex >= containerSlots_ && slotIndex < containerSlots_ + 27) {
        inventory_->setSlotByIndex(9 + (slotIndex - containerSlots_), stack);
        return;
    }
    if (slotIndex >= containerSlots_ + 27 && slotIndex < containerSlots_ + 36)
        inventory_->setSlotByIndex(slotIndex - containerSlots_ - 27, stack);
}

} // namespace Client::Gui::Screens::InGame
