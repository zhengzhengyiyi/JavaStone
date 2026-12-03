#include "client/gui/screen/ingame/MerchantScreen.h"

#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "inventory/ItemRegistry.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>

namespace Client::Gui::Screens::InGame {

namespace {
constexpr const char* kBackground =
    "minecraft/textures/gui/container/villager2.png";

int countTextWidth(const DrawContext& context, const std::string& text) {
    return context.textWidth ? context.textWidth(text, 1) :
           static_cast<int>(text.size()) * 4;
}
} // namespace

MerchantScreen::MerchantScreen(std::string title, int entityId,
                               std::shared_ptr<inventory::PlayerInventory> inventory,
                               TradeCallback onTrade, std::function<void()> onClose)
    : Client::Gui::Screen(std::move(title)),
      entityId_(entityId),
      inventory_(std::move(inventory)),
      onTrade_(std::move(onTrade)),
      onClose_(std::move(onClose)) {}

void MerchantScreen::init(int width, int height) {
    Client::Gui::Screen::init(width, height);
    (void)width; (void)height;
}

void MerchantScreen::setOffers(const std::string& title, int level,
                               int experience,
                               std::vector<village::TradeOffer> offers) {
    title_ = title;
    level_ = level;
    experience_ = experience;
    offers_ = std::move(offers);
    if (page_ > maxPage()) page_ = maxPage();
}

int MerchantScreen::maxPage() const {
    if (offers_.empty()) return 0;
    return static_cast<int>((offers_.size() - 1) / kPageSize);
}

std::vector<MerchantScreen::TradeRow>
MerchantScreen::rowRects(double mouseX, double mouseY) const {
    (void)mouseX; (void)mouseY;
    const int panelX = (width_ - kPanelW * kScale) / 2;
    const int panelY = (height_ - kPanelH * kScale) / 2;
    std::vector<TradeRow> rows;
    const int first = page_ * kPageSize;
    const int count = std::min(kPageSize,
        static_cast<int>(offers_.size()) - first);
    for (int i = 0; i < count; ++i) {
        const int cx = panelX + kListX * kScale;
        const int cy = panelY + (kListY + i * kRowH) * kScale;
        rows.push_back({first + i, cx, cy, kListW * kScale, kRowH * kScale});
    }
    return rows;
}

void MerchantScreen::render(const DrawContext& context, double mouseX,
                            double mouseY) {
    const int panelX = (width_ - kPanelW * kScale) / 2;
    const int panelY = (height_ - kPanelH * kScale) / 2;

    if (context.fill)
        context.fill(0, 0, width_, height_, 0xC0101010u);

    // Java MerchantScreen background: villager2.png (0,0,276,166-ish region
    // stretched over our 276x222 panel — the texture has slack below).
    if (context.image) {
        context.image(kBackground, panelX, panelY,
                      kPanelW * kScale, kPanelH * kScale,
                      0, 0, kPanelW, 166, 512, 256, 0xffffffffu);
    }

    // Title (villager profession name) centered at the top.
    const std::string heading = title_.empty() ? "Villager" : title_;
    const int headingX = panelX + (kPanelW * kScale) / 2 -
        (context.textWidth ? context.textWidth(heading, kScale) : 0) / 2;
    if (context.text) context.text(heading, headingX, panelY + 6 * kScale,
                                    0xffffffffu, false, kScale);

    // Level + XP bar (Java draws the villager level pips and an XP strip).
    char levelText[32];
    std::snprintf(levelText, sizeof(levelText), "Level %d", level_);
    if (context.text) {
        const int lx = panelX + 136 * kScale;
        context.text(levelText, lx, panelY + 4 * kScale, 0xff404040u, false, kScale);
        // XP progress within the current level (Java VillagerData bounds).
        const int lower = village::lowerLevelExperience(level_);
        const int upper = village::upperLevelExperience(level_);
        const int span = std::max(1, upper - lower);
        const int progress = std::clamp(experience_ - lower, 0, span);
        const int barX = lx;
        const int barY = panelY + 14 * kScale;
        const int barW = 102 * kScale;
        const int barH = 5 * kScale;
        if (context.fill) {
            context.fill(barX, barY, barX + barW, barY + barH, 0xff202020u);
            context.fill(barX, barY, barX + barW * progress / span,
                         barY + barH, 0xff80ff20u);
        }
    }

    // Page indicator when offers exceed one page.
    if (maxPage() > 0 && context.text) {
        char pageText[32];
        std::snprintf(pageText, sizeof(pageText), "%d/%d", page_ + 1,
                      maxPage() + 1);
        const int px = panelX + (kPanelW - 8) * kScale -
            (context.textWidth ? context.textWidth(pageText, kScale) : 0);
        context.text(pageText, px, panelY + (kListY - 4) * kScale,
                     0xffaaaaaau, false, kScale);
    }

    // Trade rows: buy1 [+buy2] -> sell, uses/maxUses, disabled = grayed.
    const auto rows = rowRects(mouseX, mouseY);
    for (const TradeRow& row : rows) {
        const int index = row.offerIndex;
        if (index < 0 || index >= static_cast<int>(offers_.size())) continue;
        const auto& offer = offers_[index];
        const bool hovered = mouseX >= row.x && mouseX < row.x + row.w &&
                             mouseY >= row.y && mouseY < row.y + row.h;
        const bool disabled = offer.disabled();
        const unsigned int tint = disabled ? 0x80ffffffu : 0xffffffffu;
        if (hovered && !disabled && context.fill) {
            context.fill(row.x, row.y, row.x + row.w, row.y + row.h,
                         0x40ffffffu);
        }

        int cx = row.x + 4;
        const int cy = row.y + (kRowH * kScale - 16 * kScale) / 2;
        auto drawOfferItem = [&](int itemId, int count) {
            if (itemId < 0) return;
            const inventory::ItemStack stack(itemId, count);
            AbstractInventoryScreen::drawItemIcon(context, stack, cx, cy,
                                                  16 * kScale);
            if (count > 1 && context.text) {
                char buf[16];
                std::snprintf(buf, sizeof(buf), "%d", count);
                const int tw = countTextWidth(context, buf);
                context.text(buf,
                             cx + 16 * kScale - tw - 2,
                             cy + 16 * kScale - 8 * kScale - 2,
                             tint, false, kScale);
            }
            cx += 18 * kScale;
        };
        drawOfferItem(offer.buy1Item, offer.buy1Count);
        if (offer.buy2Item >= 0) {
            if (context.text) context.text("+", cx + 2, cy + 4 * kScale,
                                           0xffaaaaaau, false, kScale);
            cx += 10 * kScale;
            drawOfferItem(offer.buy2Item, offer.buy2Count);
        }
        // Arrow between buy and sell columns.
        if (context.text) context.text("->", cx + 4, cy + 4 * kScale,
                                       0xff55ff55u, false, kScale);
        cx += 22 * kScale;
        drawOfferItem(offer.sellItem, offer.sellCount);

        // Uses counter at the row's right edge.
        if (context.text) {
            char uses[24];
            std::snprintf(uses, sizeof(uses), "%d/%d", offer.uses,
                          offer.maxUses);
            const int uw = countTextWidth(context, uses);
            context.text(uses, row.x + row.w - uw - 4, cy + 4 * kScale,
                         disabled ? 0xffff5555u : 0xffaaaaaau, false,
                         kScale);
        }
    }

    // Read-only player inventory (trades auto-pay server-side).
    if (inventory_ && context.image) {
        const int invX = panelX + 8 * kScale;
        const int storageY = panelY + 140 * kScale;
        const int hotbarY = panelY + 198 * kScale;
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 9; ++col) {
                const int sx = invX + col * 18 * kScale;
                const int sy = storageY + row * 18 * kScale;
                if (context.fill)
                    context.fill(sx, sy, sx + 16 * kScale, sy + 16 * kScale,
                                 0x44000000u);
                const auto& stack =
                    inventory_->main[9 + row * 9 + col];
                AbstractInventoryScreen::drawItemIcon(context, stack, sx, sy,
                                                      16 * kScale);
                if (stack.count > 1 && context.text) {
                    char buf[16];
                    std::snprintf(buf, sizeof(buf), "%d", stack.count);
                    const int tw = countTextWidth(context, buf);
                    context.text(buf, sx + 16 * kScale - tw - 1,
                                 sy + 16 * kScale - 8 * kScale - 1,
                                 0xffffffffu, false, kScale);
                }
            }
        }
        for (int i = 0; i < 9; ++i) {
            const int sx = invX + i * 18 * kScale;
            const int sy = hotbarY;
            if (context.fill)
                context.fill(sx, sy, sx + 16 * kScale, sy + 16 * kScale,
                             0x44000000u);
            const auto& stack = inventory_->main[i];
            AbstractInventoryScreen::drawItemIcon(context, stack, sx, sy,
                                                  16 * kScale);
            if (stack.count > 1 && context.text) {
                char buf[16];
                std::snprintf(buf, sizeof(buf), "%d", stack.count);
                const int tw = countTextWidth(context, buf);
                context.text(buf, sx + 16 * kScale - tw - 1,
                             sy + 16 * kScale - 8 * kScale - 1,
                             0xffffffffu, false, kScale);
            }
        }
    }
}

bool MerchantScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (button != 0) return false;
    // Page turn: click near the page indicator (top-right of the list).
    if (maxPage() > 0) {
        const int panelX = (width_ - kPanelW * kScale) / 2;
        const int panelY = (height_ - kPanelH * kScale) / 2;
        const int zoneX = panelX + (kPanelW - 30) * kScale;
        const int zoneY = panelY + (kListY - 6) * kScale;
        if (mouseX >= zoneX && mouseX < zoneX + 30 * kScale &&
            mouseY >= zoneY && mouseY < zoneY + 14 * kScale) {
            const int midX = zoneX + 15 * kScale;
            if (mouseX < midX) {
                if (page_ > 0) --page_;
            } else {
                if (page_ < maxPage()) ++page_;
            }
            return true;
        }
    }
    for (const TradeRow& row : rowRects(mouseX, mouseY)) {
        if (mouseX >= row.x && mouseX < row.x + row.w &&
            mouseY >= row.y && mouseY < row.y + row.h) {
            const auto& offer = offers_[row.offerIndex];
            if (!offer.disabled() && onTrade_) onTrade_(row.offerIndex);
            return true;
        }
    }
    return false;
}

bool MerchantScreen::keyPressed(int key) {
    if (key == GLFW_KEY_ESCAPE) {
        if (onClose_) onClose_();
        return true;
    }
    return Client::Gui::Screen::keyPressed(key);
}

} // namespace Client::Gui::Screens::InGame
