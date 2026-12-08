#pragma once

#include "client/gui/screen/ingame/AbstractInventoryScreen.h"

#include <algorithm>
#include <string>

namespace Client::Gui::Screens::InGame {

// Mirrors net.minecraft.client.gui.screen.ingame.CreativeInventoryScreen and
// net.minecraft.item.ItemGroup: a 195x136 panel (tab_items.png) with 12 tabs
// in Java's 6x2 arrangement drawn from tabs.png, a scrollable 9x5 item grid,
// hotbar/search/inventory special tabs and a search box.
class CreativeInventoryScreen final : public AbstractInventoryScreen {
public:
    CreativeInventoryScreen(std::shared_ptr<inventory::PlayerInventory> inventory,
                            SlotChangedCallback onSlotChanged,
                            CloseCallback onClose,
                            SlotClickCallback onSlotClick = {},
                            DropStackCallback onDropStack = {});

    void init(int width, int height) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool mouseScrolled(double amount) override;
    bool mouseMoved(double mouseX, double mouseY) override;
    bool mouseReleased(double mouseX, double mouseY, int button) override;
    bool keyPressed(int key) override;
    bool charTyped(char character) override;

protected:
    std::vector<SlotRect> buildSlots() const override;
    void quickMoveSlot(int slotIndex) override;
    int panelHeight() const override { return 136; }
    int panelWidth() const override { return 195; }
    // Java auto-scales the GUI; pick the largest scale whose tab assembly
    // (panel plus the 28px tab overhang) still fits the window.
    int guiScale() const override { return std::clamp(height_ / 200, 2, 4); }
    int visibleGridRows() const override { return 5; }
    bool hasPlayerModel() const override { return selectedTab_ == kInventoryTab; }
    int playerModelYOffset() const override { return selectedTab_ == kInventoryTab ? -22 : 140; }
    int playerModelXOffset() const override { return selectedTab_ == kInventoryTab ? 28 : 9; }
    // Java draws the creative-tab model smaller (drawEntity size 20 vs 30).
    int playerModelWidth() const override { return selectedTab_ == kInventoryTab ? 44 : 42; }
    int playerModelHeight() const override { return selectedTab_ == kInventoryTab ? 40 : 74; }
    void drawBackground(const DrawContext& context) const override;

private:
    static constexpr int kInventoryTab = 11;
    static constexpr int kSearchTab = 5;
    static constexpr int kHotbarTab = 4;

    int tabAt(double mouseX, double mouseY) const;
    bool scrollbarAt(double mouseX, double mouseY) const;
    std::vector<inventory::ItemStack> itemsForSelectedTab() const;
    int maxScrollRows() const;
    float scrollPosition() const;
    void setScrollPosition(float position);

    int selectedTab_ = 0;
    std::string searchText_;
    bool scrollbarDragging_ = false;

    // Java EnchantedBookItem.appendStacks: SEARCH gets every
    // enchantment at every level; TOOLS/COMBAT get max-level books for
    // enchantments whose type the tab lists. `needle` non-empty filters
    // by enchant name (search tab text search).
    void appendEnchantedBookVariants(
        std::vector<inventory::ItemStack>& items,
        const std::string& needle) const;
};

} // namespace Client::Gui::Screens::InGame
