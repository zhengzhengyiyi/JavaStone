#include "client/gui/screen/ingame/FurnaceScreen.h"

#include "inventory/ItemRegistry.h"

#include <cstdio>

namespace Client::Gui::Screens::InGame {

namespace {
constexpr int SLOT_PITCH = 18;
// Java FurnaceContainer slot coordinates (container space).
constexpr int INPUT_X = 56, INPUT_Y = 17;
constexpr int FUEL_X = 56, FUEL_Y = 53;
constexpr int OUTPUT_X = 116, OUTPUT_Y = 35;
constexpr int STORAGE_Y = 84;
constexpr int HOTBAR_Y = 142;
} // namespace

FurnaceScreen::FurnaceScreen(std::string title,
                             std::shared_ptr<inventory::PlayerInventory> inventory,
                             FurnaceItems furnaceItems,
                             SlotChangedCallback onSlotChanged,
                             CloseCallback onClose,
                             SlotClickCallback onSlotClick,
                             DropStackCallback onDropStack,
                             std::string textureName)
    : AbstractInventoryScreen(std::move(title), std::move(inventory),
                              std::move(onSlotChanged), std::move(onClose),
                              false, std::move(onSlotClick),
                              std::move(onDropStack)),
      furnaceItems_(std::move(furnaceItems)),
      textureName_(std::move(textureName)) {
    furnaceItems_.resize(3);
}

std::vector<AbstractInventoryScreen::SlotRect> FurnaceScreen::buildSlots() const {
    std::vector<SlotRect> slots;
    slots.reserve(39);
    // Java FurnaceContainer slot order: input(0), fuel(1), output(2),
    // storage 3..29, hotbar 30..38.
    slots.push_back({0, 0, INPUT_X, INPUT_Y});
    slots.push_back({1, 0, FUEL_X, FUEL_Y});
    slots.push_back({2, 0, OUTPUT_X, OUTPUT_Y});
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 9; ++col)
            slots.push_back({3 + row * 9 + col, 0,
                             8 + col * SLOT_PITCH, STORAGE_Y + row * SLOT_PITCH});
    for (int i = 0; i < 9; ++i)
        slots.push_back({30 + i, 0, 8 + i * SLOT_PITCH, HOTBAR_Y});
    return slots;
}

inventory::ItemStack FurnaceScreen::getSlotStack(int slotIndex) const {
    if (slotIndex >= 0 && slotIndex < 3)
        return furnaceItems_[static_cast<std::size_t>(slotIndex)];
    if (slotIndex >= 3 && slotIndex < 30)
        return inventory_->getSlotByIndex(9 + (slotIndex - 3));
    if (slotIndex >= 30 && slotIndex < 39)
        return inventory_->getSlotByIndex(slotIndex - 30);
    return inventory::ItemStack();
}

void FurnaceScreen::setSlotStack(int slotIndex,
                                 const inventory::ItemStack& stack) {
    if (slotIndex >= 0 && slotIndex < 3) {
        furnaceItems_[static_cast<std::size_t>(slotIndex)] = stack;
        return;
    }
    if (slotIndex >= 3 && slotIndex < 30) {
        inventory_->setSlotByIndex(9 + (slotIndex - 3), stack);
        return;
    }
    if (slotIndex >= 30 && slotIndex < 39)
        inventory_->setSlotByIndex(slotIndex - 30, stack);
}

bool FurnaceScreen::mouseClicked(double mouseX, double mouseY, int button) {
    // Java FurnaceResultSlot: the output slot only gives — a held stack
    // can never be placed into it.
    const int viewIndex = slotAt(mouseX, mouseY);
    if (viewIndex >= 0 && viewIndex < static_cast<int>(slots_.size()) &&
        slots_[viewIndex].slotIndex == 2 && !cursorStack_.isEmpty()) {
        return true;
    }
    return AbstractInventoryScreen::mouseClicked(mouseX, mouseY, button);
}

bool FurnaceScreen::canDragInsertSlot(int slotIndex) const {
    return slotIndex >= 0 && slotIndex != 2; // slot 2 = result, output only
}

void FurnaceScreen::quickMoveSlot(int slotIndex) {
    if (slotIndex < 0 || slotIndex >= 39) return;
    const inventory::ItemStack stack = getSlotStack(slotIndex);
    if (stack.isEmpty()) return;
    if (slotIndex < 3) {
        // Furnace slots (input/fuel/output) -> player inventory.
        const auto leftover = moveStackToSlots(stack, 3, 39);
        setSlotStack(slotIndex, leftover);
        syncSlot(slotIndex);
        return;
    }
    // Java AbstractFurnaceContainer.quickMoveStack: fuels go to the fuel
    // slot, everything else to the input slot.
    const int target = inventory::fuelBurnTimeTicks(stack.item) > 0 ? 1 : 0;
    const auto leftover = moveStackToSlots(stack, target, target + 1);
    setSlotStack(slotIndex, leftover);
    syncSlot(slotIndex);
}

void FurnaceScreen::setProperty(int propertyId, int value) {
    if (propertyId >= 0 && propertyId < 4)
        properties_[propertyId] = value;
}

// Java AbstractFurnaceContainer:
//   cookProgress = cookTimeRemaining * 24 / cookTotalTime
//   fuelProgress = burnTimeRemaining * 13 / (burnTotalTime == 0 ? 200 : burnTotalTime)
int FurnaceScreen::fuelProgress() const {
    if (properties_[0] <= 0) return 0;
    const int total = properties_[1] == 0 ? 200 : properties_[1];
    return properties_[0] * 13 / total;
}

int FurnaceScreen::cookProgress() const {
    if (properties_[3] <= 0) return 0;
    return properties_[2] * 24 / properties_[3];
}

void FurnaceScreen::drawBackground(const DrawContext& context) const {
    if (!context.image) return;
    // furnace-family textures are 256x256; the panel region is 176x166.
    char path[128];
    std::snprintf(path, sizeof(path),
                  "minecraft/textures/gui/container/%s", textureName_.c_str());
    context.image(path,
                  panelX_, panelY_, panelW_ * scale_, panelHeight() * scale_,
                  0, 0, 176, 166, 256, 256, 0xffffffffu);

    // Java FurnaceScreen: when lit, blit the flame strip growing upward from
    // the bottom of the 14x14 area at (56, 36) -> tex (176, 12-fuelProgress).
    // The cook arrow is a partial-width strip at (79, 34) -> tex (176, 14).
    const int fuel = fuelProgress();
    if (isBurning() && fuel > 0) {
        const int fh = fuel + 1;
        context.image(path,
                      panelX_ + INPUT_X * scale_,
                      panelY_ + (36 + 12 - fuel) * scale_,
                      14 * scale_, fh * scale_,
                      176, 12 - fuel, 14, fh, 256, 256, 0xffffffffu);
    }
    const int cook = cookProgress();
    if (cook > 0) {
        context.image(path,
                      panelX_ + 79 * scale_, panelY_ + 34 * scale_,
                      (cook + 1) * scale_, 16 * scale_,
                      176, 14, cook + 1, 16, 256, 256, 0xffffffffu);
    }
}

} // namespace Client::Gui::Screens::InGame
