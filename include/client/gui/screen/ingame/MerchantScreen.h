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

    MerchantScreen(std::string title, int entityId,
                   std::shared_ptr<inventory::PlayerInventory> inventory,
                   TradeCallback onTrade, std::function<void()> onClose);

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
    int maxPage() const;
    // Container-space rects for this frame's visible trade rows.
    std::vector<TradeRow> rowRects(double mouseX, double mouseY) const;

    std::string title_;
    int entityId_ = 0;
    int level_ = 1;
    int experience_ = 0;
    std::vector<village::TradeOffer> offers_;
    std::vector<int> pageOffsets_; // absolute offer index per row slot
    std::shared_ptr<inventory::PlayerInventory> inventory_;
    TradeCallback onTrade_;
    std::function<void()> onClose_;

    // Layout constants (container space, 276x222 like Java's merchant GUI).
    static constexpr int kPanelW = 276;
    static constexpr int kPanelH = 222;
    static constexpr int kScale = 2;
    static constexpr int kRowH = 18;
    static constexpr int kPageSize = 7;
    static constexpr int kListX = 5;
    static constexpr int kListY = 16;
    static constexpr int kListW = 266;
};

} // namespace Client::Gui::Screens::InGame
