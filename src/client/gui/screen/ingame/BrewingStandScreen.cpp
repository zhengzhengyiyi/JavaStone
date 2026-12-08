#include "client/gui/screen/ingame/BrewingStandScreen.h"

#include "inventory/ItemRegistry.h"

#include <cstdio>

namespace Client::Gui::Screens::InGame {

namespace {
constexpr int SLOT_PITCH = 18;
// Java BrewingStandScreen slot coordinates (container space,
// brewing_stand.png is the standard 256x256 GUI sheet).
constexpr int POTION_X[3] = {56, 79, 102};
constexpr int POTION_Y = 30;
constexpr int INGREDIENT_X = 97, INGREDIENT_Y = 53;
constexpr int FUEL_X = 56, FUEL_Y = 53;
constexpr int STORAGE_Y = 84;
constexpr int HOTBAR_Y = 142;
} // namespace

BrewingStandScreen::BrewingStandScreen(
    std::string title,
    std::shared_ptr<inventory::PlayerInventory> inventory,
    BrewingItems brewingItems,
    SlotChangedCallback onSlotChanged,
    CloseCallback onClose,
    SlotClickCallback onSlotClick,
    DropStackCallback onDropStack)
    : AbstractInventoryScreen(std::move(title), std::move(inventory),
                              std::move(onSlotChanged), std::move(onClose),
                              false, std::move(onSlotClick),
                              std::move(onDropStack)),
      brewingItems_(std::move(brewingItems)) {
    brewingItems_.resize(5);
}

std::vector<AbstractInventoryScreen::SlotRect> BrewingStandScreen::buildSlots() const {
    std::vector<SlotRect> slots;
    slots.reserve(41);
    // Java BrewingStandContainer slot order: ingredient(0),
    // potions(1-3), fuel(4), storage 5..31, hotbar 32..40.
    slots.push_back({0, 0, INGREDIENT_X, INGREDIENT_Y});
    for (int i = 0; i < 3; ++i)
        slots.push_back({1 + i, 0, POTION_X[i], POTION_Y});
    slots.push_back({4, 0, FUEL_X, FUEL_Y});
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 9; ++col)
            slots.push_back({5 + row * 9 + col, 0,
                             8 + col * SLOT_PITCH, STORAGE_Y + row * SLOT_PITCH});
    for (int i = 0; i < 9; ++i)
        slots.push_back({32 + i, 0, 8 + i * SLOT_PITCH, HOTBAR_Y});
    return slots;
}

inventory::ItemStack BrewingStandScreen::getSlotStack(int slotIndex) const {
    if (slotIndex >= 0 && slotIndex < 5)
        return brewingItems_[static_cast<std::size_t>(slotIndex)];
    if (slotIndex >= 5 && slotIndex < 32)
        return inventory_->getSlotByIndex(9 + (slotIndex - 5));
    if (slotIndex >= 32 && slotIndex < 41)
        return inventory_->getSlotByIndex(slotIndex - 32);
    return inventory::ItemStack();
}

void BrewingStandScreen::setSlotStack(int slotIndex,
                                      const inventory::ItemStack& stack) {
    if (slotIndex >= 0 && slotIndex < 5) {
        brewingItems_[static_cast<std::size_t>(slotIndex)] = stack;
        return;
    }
    if (slotIndex >= 5 && slotIndex < 32) {
        inventory_->setSlotByIndex(9 + (slotIndex - 5), stack);
        return;
    }
    if (slotIndex >= 32 && slotIndex < 41)
        inventory_->setSlotByIndex(slotIndex - 32, stack);
}

void BrewingStandScreen::quickMoveSlot(int slotIndex) {
    if (slotIndex < 0 || slotIndex >= 41) return;
    const inventory::ItemStack stack = getSlotStack(slotIndex);
    if (stack.isEmpty()) return;
    if (slotIndex < 5) {
        const auto leftover = moveStackToSlots(stack, 5, 41);
        setSlotStack(slotIndex, leftover);
        syncSlot(slotIndex);
        return;
    }
    // Java BrewingStandContainer.quickMoveStack: blaze powder goes to
    // the fuel slot, potion-family items to the potion slots, everything
    // else to the ingredient slot.
    const auto* def = inventory::ItemRegistry::byId(stack.item);
    const std::string id = def ? def->identifier : std::string();
    int target = 0;
    if (id == "minecraft:blaze_powder") target = 4;
    else if (id == "minecraft:potion" || id == "minecraft:splash_potion" ||
             id == "minecraft:lingering_potion") target = 1;
    const auto leftover = moveStackToSlots(stack, target, target + 3);
    setSlotStack(slotIndex, leftover);
    syncSlot(slotIndex);
}

void BrewingStandScreen::setProperty(int propertyId, int value) {
    if (propertyId >= 0 && propertyId < 2)
        properties_[propertyId] = value;
}

void BrewingStandScreen::drawBackground(const DrawContext& context) const {
    if (!context.image) return;
    constexpr const char* kTexture =
        "minecraft/textures/gui/container/brewing_stand.png";
    context.image(kTexture,
                  panelX_, panelY_, panelW_ * scale_, panelHeight() * scale_,
                  0, 0, 176, 166, 256, 256, 0xffffffffu);

    // Java BrewingStandScreen: the brew-progress arrow fills left->right
    // over 24 pixels while brewTime runs 0..400.
    if (properties_[0] > 0) {
        const int progress = properties_[0] * 24 / 400;
        if (progress > 0) {
            context.image(kTexture,
                          panelX_ + 65 * scale_, panelY_ + 34 * scale_,
                          progress * scale_, 16 * scale_,
                          176, 29, progress, 16, 256, 256, 0xffffffffu);
        }
    }
    // Java draws flame icons over the fuel slot while fuel > 0.
    if (properties_[1] > 0) {
        const int flames = properties_[1] > 20 ? 2 : 1;
        for (int i = 0; i < flames; ++i) {
            context.image(kTexture,
                          panelX_ + (56 + i * 7) * scale_,
                          panelY_ + (53 - 14) * scale_,
                          7 * scale_, 13 * scale_,
                          56, 0, 7, 13, 256, 256, 0xffffffffu);
        }
    }
}

} // namespace Client::Gui::Screens::InGame
