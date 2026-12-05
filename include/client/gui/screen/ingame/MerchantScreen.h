#pragma once

#include "client/gui/Screen.h"
#include "inventory/PlayerInventory.h"
#include "village/VillagerData.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Client::Gui::Screens::InGame {

/**
 * MerchantScreen — simplified port of Java's MerchantScreen for the
 * private singleplayer protocol. Shows the villager's unlocked trade
 * offers (paged 7 per page like Java's trade list), the villager level
 * and XP progress, and a read-only player inventory. Clicking a trade
 * fires onTrade_(offerIndex); the server answers with a fresh
 * OpenMerchantS2CPacket which InGameScreen pushes back via setOffers().
 */
class MerchantScreen final : public Client::Gui::Screen {
public:
    using TradeCallback = std::function<void(int offerIndex)>;
    using SlotChangedCallback =
        std::function<void(int, const inventory::ItemStack&)>;
    using DropStackCallback =
        std::function<void(const inventory::ItemStack&)>;

    MerchantScreen(std::string title, int entityId,
                   std::shared_ptr<inventory::PlayerInventory> inventory,
                   TradeCallback onTrade, std::function<void()> onClose,
                   SlotChangedCallback onSlotChanged = {},
                   DropStackCallback onDropStack = {});

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool keyPressed(int key) override;
    bool shouldCloseOnEscape() const override { return true; }
    bool pausesGame() const override { return false; }

    // Live update from the server (Java MerchantScreenHandler.setOffers).
    void setOffers(const std::string& title, int level, int experience,
                   std::vector<village::TradeOffer> offers);

private:
    struct TradeRow {
        int offerIndex = -1;
        int x = 0, y = 0, w = 0, h = 0;
    };

    int page_ = 0;
    // Java TraderInventory.recipeIndex: 0 = auto-match any offer,
    // otherwise the absolute index into offers_.
    int recipeIndex_ = 0;
    int maxPage() const;
    // Java MerchantContainer/TraderInventory: two escrow input slots plus
    // a derived output slot. Clicking a trade row selects the recipe
    // (Java SelectVillagerTradeC2SPacket); matching items in the inputs
    // reveal the sell stack in the output slot, and taking it depletes
    // the inputs and fires onTrade_.
    static bool offerMatches(const village::TradeOffer& offer,
                             const inventory::ItemStack& first,
                             const inventory::ItemStack& second);
    const village::TradeOffer* matchedOffer(int* outIndex) const;
    bool takeTradeOutput();
    int tradeSlotAt(double mouseX, double mouseY) const; // 0/1 in, 2 out
    void activateTradeSlot(int slot, int button);
    // Selecting a trade pulls its buy items from the inventory into the
    // escrow slots (only empty or already-matching slots, up to the
    // required count) so the output appears without manual dragging.
    void autoFillTradeSlot(int slot, int item, int needed);
    // Shift+click quick-move (Java ScreenHandler.quickMoveStack): player
    // inventory <-> trade input slots.
    void quickMoveInventorySlot(int slot);
    void quickMoveTradeSlot(int slot);
    inventory::ItemStack insertIntoTradeInputs(inventory::ItemStack stack);
    inventory::ItemStack insertIntoInventory(inventory::ItemStack stack);
    void dropHoveredStack(bool all);
    void returnTradeItems(); // escrowed inputs back to inventory on close
    // Container-space rects for this frame's visible trade rows.
    std::vector<TradeRow> rowRects(double mouseX, double mouseY) const;

    // Player-inventory interaction: the 36 main slots are editable like
    // Java's MerchantScreenHandler — clicks pick/place/swap stacks on a
    // cursor stack, synced via onSlotChanged_ (SetInventorySlotC2SPacket).
    int invSlotAt(double mouseX, double mouseY) const; // unified index, -1
    void activateInvSlot(int slotIndex, int button);
    void syncInvSlot(int slotIndex);
    void drawCount(const DrawContext& context, const char* text,
                   int rightX, int bottomY) const;

    std::string title_;
    int entityId_ = 0;
    int level_ = 1;
    int experience_ = 0;
    std::vector<village::TradeOffer> offers_;
    std::vector<int> pageOffsets_; // absolute offer index per row slot
    std::shared_ptr<inventory::PlayerInventory> inventory_;
    TradeCallback onTrade_;
    std::function<void()> onClose_;
    SlotChangedCallback onSlotChanged_;
    DropStackCallback onDropStack_;
    inventory::ItemStack cursorStack_;
    // Last render mouse position — keyPressed has no coordinates, so Q
    // drops resolve the hovered slot from here.
    double lastMouseX_ = 0.0;
    double lastMouseY_ = 0.0;
    // Escrowed trade inputs (Java TraderInventory slots 0/1); slot 2 is
    // derived from matchedOffer() and never stored.
    inventory::ItemStack tradeSlots_[2];

    // Layout constants in Java container pixels (MerchantScreen is
    // 276x166; ContainerScreen.playerInvY = containerHeight - 94).
    static constexpr int kPanelW = 276;
    static constexpr int kPanelH = 166;
    static constexpr int kScale = 3;
    static constexpr int kPageSize = 7;
    // Trade list rows (Java MerchantScreen.render): first item row top is
    // containerY + 17, items hang 2px lower, rows step 20px. Buy items at
    // x=10/40, sell at x=73; the scrollbar zone sits at x~94.
    static constexpr int kRowTop = 17;
    static constexpr int kRowStep = 20;
    static constexpr int kBuy1X = 10;
    static constexpr int kBuy2X = 40;
    static constexpr int kSellX = 73;
    static constexpr int kRowW = 88;
    static constexpr int kRowH = 20;
    // Player inventory slots (MerchantContainer.addPlayerSlots):
    // main at x=108+col*18, y=84+row*18; hotbar y=142.
    static constexpr int kInvX = 108;
    static constexpr int kInvTopY = 84;
    static constexpr int kHotbarY = 142;
    // Trade slots (MerchantContainer): inputs at (136,37)/(162,37),
    // TradeOutputSlot at (220,37) — 18px pitch like every container slot.
    static constexpr int kTradeSlotX[3] = {136, 162, 220};
    static constexpr int kTradeSlotY = 37;
    // Item-count badges render one gui-scale step smaller than the icons.
    static constexpr int kCountScale = kScale - 1;
};

} // namespace Client::Gui::Screens::InGame
