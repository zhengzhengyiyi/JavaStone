#include "client/gui/screen/ingame/AnvilScreen.h"

#include <cstdio>
#include <GLFW/glfw3.h>

namespace Client::Gui::Screens::InGame {

namespace {
constexpr int SLOT_PITCH = 18;
// Java AnvilContainer slot coordinates (container space).
constexpr int LEFT_X = 27, LEFT_Y = 47;
constexpr int RIGHT_X = 76, RIGHT_Y = 47;
constexpr int OUTPUT_X = 134, OUTPUT_Y = 47;
constexpr int STORAGE_Y = 84;
constexpr int HOTBAR_Y = 142;
// Java AnvilScreen nameField: (x + 62, y + 24) 103x12.
constexpr int NAME_X = 62, NAME_Y = 24, NAME_W = 103, NAME_H = 12;
} // namespace

AnvilScreen::AnvilScreen(std::string title,
                         std::shared_ptr<inventory::PlayerInventory> inventory,
                         AnvilItems anvilItems,
                         SlotChangedCallback onSlotChanged,
                         CloseCallback onClose,
                         RenameCallback onRename,
                         SlotClickCallback onSlotClick,
                         DropStackCallback onDropStack)
    : AbstractInventoryScreen(std::move(title), std::move(inventory),
                              std::move(onSlotChanged), std::move(onClose),
                              false, std::move(onSlotClick),
                              std::move(onDropStack)),
      anvilItems_(std::move(anvilItems)),
      onRename_(std::move(onRename)) {
    anvilItems_.resize(3);
}

void AnvilScreen::init(int width, int height) {
    // Keep the typed name across resizes like Java's AnvilScreen.resize.
    const std::string kept = nameField_ ? nameField_->getText() : std::string();
    AbstractInventoryScreen::init(width, height);
    nameField_ = std::make_shared<Client::Gui::TextFieldWidget>(
        panelX_ + NAME_X * scale_, panelY_ + NAME_Y * scale_,
        NAME_W * scale_, NAME_H * scale_,
        "Name", kept,
        [this](const std::string& text) {
            // Java TextFieldWidget.setMaxLength(35).
            if (onRename_) onRename_(text.substr(0, 35));
        });
    nameField_->changeFocus(true);
}

std::vector<AbstractInventoryScreen::SlotRect> AnvilScreen::buildSlots() const {
    std::vector<SlotRect> slots;
    slots.reserve(39);
    // Java AnvilContainer slot order: left(0), right(1), result(2),
    // storage 3..29, hotbar 30..38.
    slots.push_back({0, 0, LEFT_X, LEFT_Y});
    slots.push_back({1, 0, RIGHT_X, RIGHT_Y});
    slots.push_back({2, 0, OUTPUT_X, OUTPUT_Y});
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 9; ++col)
            slots.push_back({3 + row * 9 + col, 0,
                             8 + col * SLOT_PITCH, STORAGE_Y + row * SLOT_PITCH});
    for (int i = 0; i < 9; ++i)
        slots.push_back({30 + i, 0, 8 + i * SLOT_PITCH, HOTBAR_Y});
    return slots;
}

inventory::ItemStack AnvilScreen::getSlotStack(int slotIndex) const {
    if (slotIndex >= 0 && slotIndex < 3)
        return anvilItems_[static_cast<std::size_t>(slotIndex)];
    if (slotIndex >= 3 && slotIndex < 30)
        return inventory_->getSlotByIndex(9 + (slotIndex - 3));
    if (slotIndex >= 30 && slotIndex < 39)
        return inventory_->getSlotByIndex(slotIndex - 30);
    return inventory::ItemStack();
}

void AnvilScreen::setSlotStack(int slotIndex,
                               const inventory::ItemStack& stack) {
    if (slotIndex >= 0 && slotIndex < 3) {
        anvilItems_[static_cast<std::size_t>(slotIndex)] = stack;
        return;
    }
    if (slotIndex >= 3 && slotIndex < 30) {
        inventory_->setSlotByIndex(9 + (slotIndex - 3), stack);
        return;
    }
    if (slotIndex >= 30 && slotIndex < 39)
        inventory_->setSlotByIndex(slotIndex - 30, stack);
}

void AnvilScreen::setProperty(int propertyId, int value) {
    if (propertyId == 0) levelCost_ = value;
}

bool AnvilScreen::mouseClicked(double mouseX, double mouseY, int button) {
    lastMouseX_ = mouseX;
    lastMouseY_ = mouseY;
    if (nameField_ && nameField_->mouseClicked(mouseX, mouseY, button))
        return true;
    // Java AnvilResultSlot: the output slot only gives — a held stack
    // can never be placed into it.
    const int viewIndex = slotAt(mouseX, mouseY);
    if (viewIndex >= 0 && viewIndex < static_cast<int>(slots_.size()) &&
        slots_[viewIndex].slotIndex == 2 && !cursorStack_.isEmpty()) {
        return true;
    }
    return AbstractInventoryScreen::mouseClicked(mouseX, mouseY, button);
}

bool AnvilScreen::canDragInsertSlot(int slotIndex) const {
    return slotIndex >= 0 && slotIndex != 2; // slot 2 = result, output only
}

bool AnvilScreen::mouseMoved(double mouseX, double mouseY) {
    lastMouseX_ = mouseX;
    lastMouseY_ = mouseY;
    return AbstractInventoryScreen::mouseMoved(mouseX, mouseY);
}

bool AnvilScreen::fieldHovered() const {
    return nameField_ && lastMouseX_ >= 0.0 &&
           nameField_->isMouseOver(lastMouseX_, lastMouseY_);
}

bool AnvilScreen::keyPressed(int key) {
    if (fieldHovered()) {
        // Typing mode: the bar owns every key except ESC, which still
        // closes the screen. Letters/digits arrive via charTyped, so
        // swallowing their key events here stops E-close and hotbar
        // swaps while the cursor is over the bar.
        nameField_->changeFocus(true);
        if (nameField_->keyPressed(key)) return true;
        if (key == GLFW_KEY_ESCAPE)
            return AbstractInventoryScreen::keyPressed(key);
        return true;
    }
    return AbstractInventoryScreen::keyPressed(key);
}

bool AnvilScreen::charTyped(char character) {
    if (fieldHovered()) {
        nameField_->changeFocus(true);
        if (nameField_->charTyped(character)) return true;
    }
    return false;
}

void AnvilScreen::quickMoveSlot(int slotIndex) {
    if (slotIndex < 0 || slotIndex >= 39) return;
    const inventory::ItemStack stack = getSlotStack(slotIndex);
    if (stack.isEmpty()) return;
    if (slotIndex < 3) {
        // Anvil slots (inputs/result) -> player inventory.
        const auto leftover = moveStackToSlots(stack, 3, 39);
        setSlotStack(slotIndex, leftover);
        syncSlot(slotIndex);
        return;
    }
    // Java AnvilContainer.quickMoveStack: player items go into the two
    // input slots (left first, then right).
    const auto leftover = moveStackToSlots(stack, 0, 2);
    setSlotStack(slotIndex, leftover);
    syncSlot(slotIndex);
}

void AnvilScreen::drawBackground(const DrawContext& context) const {
    if (!context.image) return;
    // anvil.png is 256x256; the panel region is 176x166 like the furnace.
    context.image("minecraft/textures/gui/container/anvil.png",
                  panelX_, panelY_, panelW_ * scale_, panelHeight() * scale_,
                  0, 0, 176, 166, 256, 256, 0xffffffffu);
}

void AnvilScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    AbstractInventoryScreen::render(context, mouseX, mouseY);
    // Java AnvilScreen.drawForeground: level cost text near the result
    // slot — green when payable, red when not (no XP tracking on the
    // private server, so anything > 0 renders green like creative).
    if (context.text && levelCost_ > 0) {
        const std::string costText = std::to_string(levelCost_);
        context.text(costText,
                     panelX_ + 99 * scale_, panelY_ + 45 * scale_,
                     0xFF80FF20u, false, std::max(1, scale_ - 1));
    }
    if (nameField_) {
        // Cursor only shows while hovered, matching the input ownership.
        nameField_->changeFocus(nameField_->isMouseOver(mouseX, mouseY));
        nameField_->render(context, mouseX, mouseY);
    }
}

} // namespace Client::Gui::Screens::InGame
