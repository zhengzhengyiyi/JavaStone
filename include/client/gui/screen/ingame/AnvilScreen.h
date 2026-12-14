#pragma once

#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "inventory/ItemStack.h"

#include <memory>
#include <string>
#include <vector>

namespace Client::Gui::Screens::InGame {

// Mirrors net.minecraft.client.gui.screen.ingame.AnvilScreen.
// Window indices follow Java's AnvilContainer: 0 = left input, 1 = right
// input, 2 = result, 3..29 = player storage, 30..38 = hotbar. The level
// cost arrives via container property 0; rename text goes out through
// RenameItemC2SPacket like Java's RenameItemC2SPacket.
class AnvilScreen final : public AbstractInventoryScreen {
public:
    using AnvilItems = std::vector<inventory::ItemStack>;
    using RenameCallback = std::function<void(const std::string&)>;

    AnvilScreen(std::string title,
                std::shared_ptr<inventory::PlayerInventory> inventory,
                AnvilItems anvilItems,
                SlotChangedCallback onSlotChanged,
                CloseCallback onClose,
                RenameCallback onRename,
                SlotClickCallback onSlotClick = {},
                DropStackCallback onDropStack = {});

    const AnvilItems& anvilItems() const { return anvilItems_; }
    void setAnvilItems(const AnvilItems& items) { anvilItems_ = items; }

    void setWindowStack(int windowIndex, const inventory::ItemStack& stack) override {
        setSlotStack(windowIndex, stack);
    }

    // Java ContainerPropertyDelegate property 0 = level cost.
    void setProperty(int propertyId, int value);

protected:
    void init(int width, int height) override;
    void drawBackground(const DrawContext& context) const override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    std::vector<SlotRect> buildSlots() const override;
    int panelHeight() const override { return 166; }
    bool hasArmorSlots() const override { return false; }
    bool hasPlayerModel() const override { return false; }
    int hotbarWindowIndex(int hotbar) const override { return 30 + hotbar; }

    inventory::ItemStack getSlotStack(int slotIndex) const override;
    void setSlotStack(int slotIndex,
                      const inventory::ItemStack& stack) override;
    void quickMoveSlot(int slotIndex) override;
    // Slot 2 is the anvil result — output only, rejects drag inserts.
    bool canDragInsertSlot(int slotIndex) const override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool mouseMoved(double mouseX, double mouseY) override;
    bool keyPressed(int key) override;
    bool charTyped(char character) override;

private:
    // The name bar owns keyboard input only while the cursor hovers it —
    // like Java's focused TextFieldWidget. Moving off the bar hands E,
    // digits and Q back to the screen; ESC always closes.
    bool fieldHovered() const;

    AnvilItems anvilItems_;
    int levelCost_ = 0;
    std::shared_ptr<Client::Gui::TextFieldWidget> nameField_;
    RenameCallback onRename_;
    double lastMouseX_ = -1.0;
    double lastMouseY_ = -1.0;
};

} // namespace Client::Gui::Screens::InGame
