#include "client/gui/screen/ingame/MerchantScreen.h"

#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "inventory/ItemRegistry.h"
#include "render/Window.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>

namespace Client::Gui::Screens::InGame {

namespace {
constexpr const char* kBackground =
    "minecraft/textures/gui/container/villager2.png";

int countTextWidth(const DrawContext& context, const std::string& text,
                   int scale) {
    return context.textWidth ? context.textWidth(text, scale) :
           static_cast<int>(text.size()) * 4 * scale;
}
} // namespace

MerchantScreen::MerchantScreen(std::string title, int entityId,
                               std::shared_ptr<inventory::PlayerInventory> inventory,
                               TradeCallback onTrade, std::function<void()> onClose,
                               SlotChangedCallback onSlotChanged,
                               DropStackCallback onDropStack)
    : Client::Gui::Screen(std::move(title)),
      entityId_(entityId),
      inventory_(std::move(inventory)),
      onTrade_(std::move(onTrade)),
      onClose_(std::move(onClose)),
      onSlotChanged_(std::move(onSlotChanged)),
      onDropStack_(std::move(onDropStack)) {}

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
    // Java keeps the recipe index across offer refreshes; an
    // out-of-range index falls back to auto-match (0).
    if (recipeIndex_ != 0 &&
        (recipeIndex_ < 0 ||
         recipeIndex_ >= static_cast<int>(offers_.size())))
        recipeIndex_ = 0;
}

int MerchantScreen::maxPage() const {
    if (offers_.empty()) return 0;
    return static_cast<int>((offers_.size() - 1) / kPageSize);
}

bool MerchantScreen::offerMatches(const village::TradeOffer& offer,
                                  const inventory::ItemStack& first,
                                  const inventory::ItemStack& second) {
    // Java TradeOffer.matchesBuyItems/acceptsBuy: item equality ignoring
    // damage (our offers carry no NBT), count must cover the cost; an
    // empty buy slot only matches an empty sample.
    auto accepts = [](const inventory::ItemStack& given, int item,
                      int count) {
        if (item < 0) return given.isEmpty();
        return !given.isEmpty() && given.item == item &&
               given.count >= count;
    };
    return accepts(first, offer.buy1Item, offer.buy1Count) &&
           accepts(second, offer.buy2Item, offer.buy2Count);
}

const village::TradeOffer* MerchantScreen::matchedOffer(int* outIndex) const {
    if (outIndex) *outIndex = -1;
    if (offers_.empty()) return nullptr;
    // Java TraderInventory.updateRecipes: an empty slot 0 promotes slot 1
    // to the "first" candidate with an empty second.
    inventory::ItemStack first, second;
    if (tradeSlots_[0].isEmpty()) {
        first = tradeSlots_[1];
    } else {
        first = tradeSlots_[0];
        second = tradeSlots_[1];
    }
    if (first.isEmpty()) return nullptr;
    auto find = [&](const inventory::ItemStack& f,
                    const inventory::ItemStack& s) -> int {
        // Java TraderOfferList.getValidRecipe: recipeIndex 0 (or out of
        // range) scans all offers; otherwise only that recipe matches.
        if (recipeIndex_ > 0 &&
            recipeIndex_ < static_cast<int>(offers_.size())) {
            return offerMatches(offers_[recipeIndex_], f, s)
                       ? recipeIndex_ : -1;
        }
        for (int i = 0; i < static_cast<int>(offers_.size()); ++i)
            if (offerMatches(offers_[i], f, s)) return i;
        return -1;
    };
    int index = find(first, second);
    if (index < 0) index = find(second, first);
    if (index < 0) return nullptr;
    const auto& offer = offers_[index];
    if (offer.disabled()) return nullptr;
    if (outIndex) *outIndex = index;
    return &offer;
}

bool MerchantScreen::takeTradeOutput() {
    int index = -1;
    const auto* offer = matchedOffer(&index);
    if (!offer || index < 0) return false;
    const inventory::ItemStack sell(offer->sellItem, offer->sellCount);
    // Same cursor rules as a normal slot pickup.
    if (!cursorStack_.isEmpty() &&
        (cursorStack_.item != sell.item ||
         cursorStack_.customName != sell.customName ||
         cursorStack_.count + sell.count > cursorStack_.getMaxCount())) return false;
    // Java TradeOffer.depleteBuyItems: consume the buy counts from the
    // matching slot order, then the swapped order as fallback.
    auto deplete = [&](inventory::ItemStack& f, inventory::ItemStack& s) {
        if (!offerMatches(*offer, f, s)) return false;
        f.count -= offer->buy1Count;
        if (f.count <= 0) f = inventory::ItemStack();
        if (offer->buy2Item >= 0) {
            s.count -= offer->buy2Count;
            if (s.count <= 0) s = inventory::ItemStack();
        }
        return true;
    };
    if (!deplete(tradeSlots_[0], tradeSlots_[1]) &&
        !deplete(tradeSlots_[1], tradeSlots_[0])) return false;
    if (cursorStack_.isEmpty()) cursorStack_ = sell;
    else cursorStack_.count += sell.count;
    // Server bookkeeping only (uses/XP/level): the items already moved
    // through the synced inventory/escrow slots.
    if (onTrade_) onTrade_(index);
    return true;
}

int MerchantScreen::tradeSlotAt(double mouseX, double mouseY) const {
    const int panelX = (width_ - kPanelW * kScale) / 2;
    const int panelY = (height_ - kPanelH * kScale) / 2;
    const int pitch = 18 * kScale;
    for (int i = 0; i < 3; ++i) {
        const int sx = panelX + kTradeSlotX[i] * kScale;
        const int sy = panelY + kTradeSlotY * kScale;
        if (mouseX >= sx && mouseX < sx + pitch &&
            mouseY >= sy && mouseY < sy + pitch) return i;
    }
    return -1;
}

void MerchantScreen::activateTradeSlot(int slot, int button) {
    if (slot < 0 || slot > 1) return;
    inventory::ItemStack& current = tradeSlots_[slot];
    const bool rightClick = button == 1;
    if (!rightClick) {
        if (cursorStack_.isEmpty()) {
            if (!current.isEmpty()) {
                cursorStack_ = current;
                current = inventory::ItemStack();
            }
        } else if (current.isEmpty() ||
                   (inventory::itemStackDataEqual(current, cursorStack_) &&
                    current.count < current.getMaxCount())) {
            const int moved = current.isEmpty()
                ? std::min(cursorStack_.count, cursorStack_.getMaxCount())
                : std::min(current.getMaxCount() - current.count, cursorStack_.count);
            if (current.isEmpty()) {
                current = inventory::itemStackWithCount(cursorStack_, moved);
            } else {
                current.count += moved;
            }
            cursorStack_.count -= moved;
            if (cursorStack_.count <= 0) cursorStack_ = inventory::ItemStack();
        } else {
            std::swap(current, cursorStack_);
        }
        return;
    }
    if (cursorStack_.isEmpty()) {
        if (!current.isEmpty()) {
            const int taken = (current.count + 1) / 2;
            cursorStack_ = inventory::itemStackWithCount(current, taken);
            current.count -= taken;
            if (current.count <= 0) current = inventory::ItemStack();
        }
    } else if (current.isEmpty() ||
               (inventory::itemStackDataEqual(current, cursorStack_) &&
                current.count < current.getMaxCount())) {
        if (current.isEmpty()) {
            current = inventory::itemStackWithCount(cursorStack_, 0);
        }
        current.count += 1;
        cursorStack_.count -= 1;
        if (cursorStack_.count <= 0) cursorStack_ = inventory::ItemStack();
    }
}

void MerchantScreen::autoFillTradeSlot(int slot, int item, int needed) {
    if (!inventory_ || slot < 0 || slot > 1 || item < 0 || needed <= 0)
        return;
    auto& ts = tradeSlots_[slot];
    // Leave foreign items alone — the player manages those manually.
    if (!ts.isEmpty() && ts.item != item) return;
    const int deficit = needed - (ts.isEmpty() ? 0 : ts.count);
    if (deficit <= 0) return;
    int taken = 0;
    for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE &&
                    taken < deficit; ++i) {
        auto& s = inventory_->main[static_cast<std::size_t>(i)];
        if (s.isEmpty() || s.item != item) continue;
        const int take = std::min(s.count, deficit - taken);
        s.count -= take;
        taken += take;
        if (s.count <= 0) s = inventory::ItemStack();
        syncInvSlot(i);
    }
    if (taken <= 0) return;
    if (ts.isEmpty()) ts = inventory::ItemStack(item, taken);
    else ts.count += taken;
}

inventory::ItemStack MerchantScreen::insertIntoInventory(
    inventory::ItemStack stack) {
    if (!inventory_ || stack.isEmpty()) return stack;
    const int maxStack = stack.getMaxCount();
    // Merge into same-item stacks first, then empty slots — same order
    // as Java's quick-move insert.
    for (int pass = 0; pass < 2 && !stack.isEmpty(); ++pass) {
        for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE &&
                        !stack.isEmpty(); ++i) {
            auto& slot = inventory_->main[static_cast<std::size_t>(i)];
            const bool merge = pass == 0 && !slot.isEmpty() &&
                inventory::itemStackDataEqual(slot, stack) &&
                slot.count < maxStack;
            const bool empty = pass == 1 && slot.isEmpty();
            if (!merge && !empty) continue;
            const int room = merge ? maxStack - slot.count : maxStack;
            const int moved = std::min(room, stack.count);
            if (merge) slot.count += moved;
            else slot = inventory::itemStackWithCount(stack, moved);
            stack.count -= moved;
            syncInvSlot(i);
        }
    }
    if (stack.count <= 0) stack = inventory::ItemStack();
    return stack;
}

inventory::ItemStack MerchantScreen::insertIntoTradeInputs(
    inventory::ItemStack stack) {
    if (stack.isEmpty()) return stack;
    const int maxStack = stack.getMaxCount();
    for (int pass = 0; pass < 2 && !stack.isEmpty(); ++pass) {
        for (int t = 0; t < 2 && !stack.isEmpty(); ++t) {
            auto& ts = tradeSlots_[t];
            const bool merge = pass == 0 && !ts.isEmpty() &&
                inventory::itemStackDataEqual(ts, stack) &&
                ts.count < maxStack;
            const bool empty = pass == 1 && ts.isEmpty();
            if (!merge && !empty) continue;
            const int room = merge ? maxStack - ts.count : maxStack;
            const int moved = std::min(room, stack.count);
            if (merge) ts.count += moved;
            else ts = inventory::itemStackWithCount(stack, moved);
            stack.count -= moved;
        }
    }
    if (stack.count <= 0) stack = inventory::ItemStack();
    return stack;
}

void MerchantScreen::quickMoveInventorySlot(int slot) {
    if (!inventory_ || slot < 0 ||
        slot >= inventory::PlayerInventory::MAIN_SIZE) return;
    auto& s = inventory_->main[static_cast<std::size_t>(slot)];
    s = insertIntoTradeInputs(s);
    syncInvSlot(slot);
}

void MerchantScreen::quickMoveTradeSlot(int slot) {
    if (slot < 0 || slot > 1) return;
    tradeSlots_[slot] = insertIntoInventory(tradeSlots_[slot]);
}

void MerchantScreen::dropHoveredStack(bool all) {
    if (!onDropStack_) return;
    // Trade input slots count as hovered slots too (Java slot -999 drop).
    const int tradeSlot = tradeSlotAt(lastMouseX_, lastMouseY_);
    if (tradeSlot >= 0 && tradeSlot <= 1 && !tradeSlots_[tradeSlot].isEmpty()) {
        auto& s = tradeSlots_[tradeSlot];
        const int dropped = all ? s.count : 1;
        onDropStack_(inventory::itemStackWithCount(s, dropped));
        s.count -= dropped;
        if (s.count <= 0) s = inventory::ItemStack();
        return;
    }
    const int slot = invSlotAt(lastMouseX_, lastMouseY_);
    if (slot < 0 || !inventory_) return;
    auto& s = inventory_->main[static_cast<std::size_t>(slot)];
    if (s.isEmpty()) return;
    const int dropped = all ? s.count : 1;
    onDropStack_(inventory::itemStackWithCount(s, dropped));
    s.count -= dropped;
    if (s.count <= 0) s = inventory::ItemStack();
    syncInvSlot(slot);
}

void MerchantScreen::returnTradeItems() {
    if (!inventory_) {
        tradeSlots_[0] = inventory::ItemStack();
        tradeSlots_[1] = inventory::ItemStack();
        return;
    }
    for (auto& stack : tradeSlots_) {
        if (stack.isEmpty()) continue;
        const auto leftover = insertIntoInventory(stack);
        if (!leftover.isEmpty() && onDropStack_) onDropStack_(leftover);
        stack = inventory::ItemStack();
    }
}

int MerchantScreen::invSlotAt(double mouseX, double mouseY) const {
    if (!inventory_) return -1;
    const int panelX = (width_ - kPanelW * kScale) / 2;
    const int panelY = (height_ - kPanelH * kScale) / 2;
    const int invX = panelX + kInvX * kScale;
    const int storageY = panelY + kInvTopY * kScale;
    const int hotbarY = panelY + kHotbarY * kScale;
    const int pitch = 18 * kScale;
    for (int row = 0; row < 3; ++row) {
        for (int col = 0; col < 9; ++col) {
            const int sx = invX + col * pitch;
            const int sy = storageY + row * pitch;
            if (mouseX >= sx && mouseX < sx + pitch &&
                mouseY >= sy && mouseY < sy + pitch)
                return 9 + row * 9 + col;
        }
    }
    for (int i = 0; i < 9; ++i) {
        const int sx = invX + i * pitch;
        if (mouseX >= sx && mouseX < sx + pitch &&
            mouseY >= hotbarY && mouseY < hotbarY + pitch)
            return i;
    }
    return -1;
}

void MerchantScreen::syncInvSlot(int slotIndex) {
    if (onSlotChanged_ && slotIndex >= 0 && inventory_)
        onSlotChanged_(slotIndex, inventory_->getSlotByIndex(slotIndex));
}

void MerchantScreen::activateInvSlot(int slotIndex, int button) {
    if (!inventory_ || slotIndex < 0 ||
        slotIndex >= inventory::PlayerInventory::MAIN_SIZE) return;
    const inventory::ItemStack current =
        inventory_->getSlotByIndex(slotIndex);
    const bool rightClick = button == 1;

    if (!rightClick) {
        if (cursorStack_.isEmpty()) {
            if (!current.isEmpty()) {
                cursorStack_ = current;
                inventory_->setSlotByIndex(slotIndex, inventory::ItemStack());
                syncInvSlot(slotIndex);
            }
        } else if (current.isEmpty() ||
                   (inventory::itemStackDataEqual(current, cursorStack_) &&
                    current.count < current.getMaxCount())) {
            const int moved = current.isEmpty()
                ? std::min(cursorStack_.count, cursorStack_.getMaxCount())
                : std::min(current.getMaxCount() - current.count, cursorStack_.count);
            inventory::ItemStack next = current.isEmpty()
                ? inventory::itemStackWithCount(cursorStack_, moved)
                : current;
            if (!current.isEmpty()) next.count += moved;
            cursorStack_.count -= moved;
            if (cursorStack_.count <= 0) cursorStack_ = inventory::ItemStack();
            inventory_->setSlotByIndex(slotIndex, next);
            syncInvSlot(slotIndex);
        } else {
            inventory_->setSlotByIndex(slotIndex, cursorStack_);
            cursorStack_ = current;
            syncInvSlot(slotIndex);
        }
        return;
    }

    // Right click: pick up half the stack, or place a single item.
    if (cursorStack_.isEmpty()) {
        if (!current.isEmpty()) {
            const int taken = (current.count + 1) / 2;
            cursorStack_ = inventory::itemStackWithCount(current, taken);
            inventory::ItemStack next = current;
            next.count -= taken;
            inventory_->setSlotByIndex(slotIndex, next);
            syncInvSlot(slotIndex);
        }
    } else if (current.isEmpty() ||
               (inventory::itemStackDataEqual(current, cursorStack_) &&
                current.count < current.getMaxCount())) {
        inventory::ItemStack next = current.isEmpty()
            ? inventory::itemStackWithCount(cursorStack_, 0)
            : current;
        next.count += 1;
        cursorStack_.count -= 1;
        if (cursorStack_.count <= 0) cursorStack_ = inventory::ItemStack();
        inventory_->setSlotByIndex(slotIndex, next);
        syncInvSlot(slotIndex);
    }
}

void MerchantScreen::drawCount(const DrawContext& context, const char* text,
                               int rightX, int bottomY) const {
    if (!context.text) return;
    const std::string s = text;
    const int tw = countTextWidth(context, s, kCountScale);
    const int th = 8 * kCountScale;
    context.text(s, rightX - tw, bottomY - th,
                 0xffffffffu, false, kCountScale);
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
        const int cx = panelX + 4 * kScale;
        const int cy = panelY + (kRowTop + i * kRowStep) * kScale;
        rows.push_back({first + i, cx, cy, kRowW * kScale, kRowH * kScale});
    }
    return rows;
}

void MerchantScreen::render(const DrawContext& context, double mouseX,
                            double mouseY) {
    lastMouseX_ = mouseX;
    lastMouseY_ = mouseY;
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

    // Java MerchantScreen drawForeground: profession title + "- Level N"
    // centered on x=187, "Trades" label centered on x=53, player name
    // label above the inventory grid at (107, 72) — all at y=6/72.
    const std::string heading = title_.empty() ? "Villager" : title_;
    char levelSuffix[24];
    std::snprintf(levelSuffix, sizeof(levelSuffix), " - Level %d", level_);
    const std::string fullHeading = heading + levelSuffix;
    const int headingW = context.textWidth
        ? context.textWidth(fullHeading, kScale) : 0;
    if (context.text) {
        context.text(fullHeading, panelX + (187 * kScale) - headingW / 2,
                     panelY + 6 * kScale, 0xff404040u, false, kScale);
        const std::string tradesLabel = "Trades";
        const int tw = context.textWidth
            ? context.textWidth(tradesLabel, kScale) : 0;
        context.text(tradesLabel, panelX + (53 * kScale) - tw / 2,
                     panelY + 6 * kScale, 0xff404040u, false, kScale);
    }

    // XP bar (Java method_19413): track at (136,16) 102x5, progress fill.
    if (context.fill) {
        const int barX = panelX + 136 * kScale;
        const int barY = panelY + 16 * kScale;
        const int barW = 102 * kScale;
        const int barH = 5 * kScale;
        context.fill(barX, barY, barW, barH, 0xff202020u);
        const int lower = village::lowerLevelExperience(level_);
        const int upper = village::upperLevelExperience(level_);
        const int span = std::max(1, upper - lower);
        const int progress = std::clamp(experience_ - lower, 0, span);
        context.fill(barX, barY, barW * progress / span,
                     barH, 0xff80ff20u);
    }

    // Trade rows: Java renders each offer's items as icons at
    // (x=10 buy1, x=40 buy2, x=73 sell), item top = rowTop+2, rows step
    // 20px. Clicking a row selects the offer (our page model instead of
    // Java's pixel scroll).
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
            context.fill(row.x, row.y, row.w, row.h, 0x40ffffffu);
        }

        const int cy = row.y + 2 * kScale;
        auto drawOfferItem = [&](int itemId, int count, int xOff) {
            if (itemId < 0) return;
            const inventory::ItemStack stack(itemId, count);
            const int ix = row.x + xOff * kScale;
            AbstractInventoryScreen::drawItemIcon(context, stack, ix, cy,
                                                  16 * kScale);
            // Java renderGuiItemOverlay: stack-size badge bottom-right.
            if (count > 1) {
                char buf[16];
                std::snprintf(buf, sizeof(buf), "%d", count);
                drawCount(context, buf, ix + 16 * kScale - 2,
                          cy + 16 * kScale - 2);
            }
        };
        drawOfferItem(offer.buy1Item, offer.buy1Count, kBuy1X - 4);
        if (offer.buy2Item >= 0) {
            if (context.text)
                context.text("+", row.x + (kBuy2X - 12) * kScale, cy + 4 * kScale,
                             0xffaaaaaau, false, kScale);
            drawOfferItem(offer.buy2Item, offer.buy2Count, kBuy2X - 4);
        }
        // Direction arrow between the buy cluster and the sell icon
        // (Java draws a 10x9 sprite at x=60).
        if (context.text)
            context.text(">", row.x + (kSellX - 14) * kScale, cy + 4 * kScale,
                         0xff55ff55u, false, kScale);
        drawOfferItem(offer.sellItem, offer.sellCount, kSellX - 4);
    }

    // Trade slots (Java MerchantContainer): inputs at (136,37)/(162,37)
    // hold escrowed player items; the output slot at (220,37) shows the
    // matched offer's sell stack — empty until the inputs match.
    {
        int matchedIndex = -1;
        const auto* matched = matchedOffer(&matchedIndex);
        const int tradeY = panelY + kTradeSlotY * kScale;
        const int pitch = 18 * kScale;
        const int hoveredTrade = tradeSlotAt(mouseX, mouseY);
        for (int i = 0; i < 3; ++i) {
            const int sx = panelX + kTradeSlotX[i] * kScale;
            const int sy = tradeY;
            if (context.fill && hoveredTrade == i)
                context.fill(sx, sy, pitch, pitch, 0x40ffffffu);
            inventory::ItemStack stack;
            if (i < 2) stack = tradeSlots_[i];
            else if (matched)
                stack = inventory::ItemStack(matched->sellItem,
                                             matched->sellCount);
            if (stack.isEmpty()) continue;
            AbstractInventoryScreen::drawItemIcon(context, stack, sx, sy,
                                                  16 * kScale);
            if (stack.count > 1) {
                char buf[16];
                std::snprintf(buf, sizeof(buf), "%d", stack.count);
                drawCount(context, buf, sx + pitch - 2, sy + pitch - 2);
            }
        }
    }

    // Editable player inventory (Java MerchantContainer slots): storage
    // rows at x=108+col*18 / y=84+row*18, hotbar at y=142. Click/drag
    // moves stacks on cursorStack_; every mutation syncs to the server.
    const int hoveredSlot = invSlotAt(mouseX, mouseY);
    if (inventory_ && context.image) {
        const int invX = panelX + kInvX * kScale;
        const int storageY = panelY + kInvTopY * kScale;
        const int hotbarY = panelY + kHotbarY * kScale;
        if (context.text) {
            const std::string invLabel = "Inventory";
            const int iw = context.textWidth
                ? context.textWidth(invLabel, kScale) : 0;
            context.text(invLabel, panelX + (kInvX - 1) * kScale,
                         panelY + (kInvTopY - 12) * kScale,
                         0xff404040u, false, kScale);
            (void)iw;
        }
        for (int row = 0; row < 3; ++row) {
            for (int col = 0; col < 9; ++col) {
                const int sx = invX + col * 18 * kScale;
                const int sy = storageY + row * 18 * kScale;
                const int slotIndex = 9 + row * 9 + col;
                if (context.fill && hoveredSlot == slotIndex)
                    context.fill(sx, sy, 18 * kScale, 18 * kScale,
                                 0x40ffffffu);
                const auto& stack = inventory_->main[slotIndex];
                AbstractInventoryScreen::drawItemIcon(context, stack, sx, sy,
                                                      16 * kScale);
                if (stack.count > 1) {
                    char buf[16];
                    std::snprintf(buf, sizeof(buf), "%d", stack.count);
                    drawCount(context, buf, sx + 18 * kScale - 2,
                              sy + 18 * kScale - 2);
                }
            }
        }
        for (int i = 0; i < 9; ++i) {
            const int sx = invX + i * 18 * kScale;
            const int sy = hotbarY;
            if (context.fill && hoveredSlot == i)
                context.fill(sx, sy, 18 * kScale, 18 * kScale, 0x40ffffffu);
            const auto& stack = inventory_->main[i];
            AbstractInventoryScreen::drawItemIcon(context, stack, sx, sy,
                                                  16 * kScale);
            if (stack.count > 1) {
                char buf[16];
                std::snprintf(buf, sizeof(buf), "%d", stack.count);
                drawCount(context, buf, sx + 18 * kScale - 2,
                          sy + 18 * kScale - 2);
            }
        }
    }

    // Cursor stack follows the mouse, like Java's carried item.
    if (!cursorStack_.isEmpty()) {
        const int iconSize = 16 * kScale;
        const int cx = static_cast<int>(mouseX) - iconSize / 2;
        const int cy = static_cast<int>(mouseY) - iconSize / 2;
        AbstractInventoryScreen::drawItemIcon(context, cursorStack_,
                                              cx, cy, iconSize);
        if (cursorStack_.count > 1) {
            char buf[16];
            std::snprintf(buf, sizeof(buf), "%d", cursorStack_.count);
            drawCount(context, buf,
                      static_cast<int>(mouseX) + iconSize / 2 - 2,
                      static_cast<int>(mouseY) + iconSize / 2 - 2);
        }
    }

    // Page turn controls where Java's scrollbar sits (x~94): "<" / ">"
    // above the trade list when offers exceed one page.
    if (maxPage() > 0 && context.text) {
        const int bx = panelX + 91 * kScale;
        const int by = panelY + 17 * kScale;
        if (context.fill) {
            context.fill(bx, by, 12 * kScale, 12 * kScale, 0x60000000u);
            context.fill(bx, by + 14 * kScale, 12 * kScale,
                         12 * kScale, 0x60000000u);
        }
        context.text("<", bx + 3 * kScale, by + 2 * kScale, 0xffffffffu,
                     false, kScale);
        context.text(">", bx + 3 * kScale, by + 16 * kScale, 0xffffffffu,
                     false, kScale);
    }
}

bool MerchantScreen::mouseClicked(double mouseX, double mouseY, int button) {
    // Java ContainerScreen: clicking outside the panel drops the cursor
    // stack as an item entity (slot -999 / THROW semantics).
    {
        const int panelX = (width_ - kPanelW * kScale) / 2;
        const int panelY = (height_ - kPanelH * kScale) / 2;
        const bool insidePanel =
            mouseX >= panelX && mouseX < panelX + kPanelW * kScale &&
            mouseY >= panelY && mouseY < panelY + kPanelH * kScale;
        if (!insidePanel) {
            if (!cursorStack_.isEmpty() && onDropStack_) {
                onDropStack_(cursorStack_);
                cursorStack_ = inventory::ItemStack();
            }
            return true;
        }
    }
    const bool shift =
        Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_SHIFT) ||
        Render::Window::isKeyDownGlobal(GLFW_KEY_RIGHT_SHIFT);
    // Trade rows and page buttons are left-click only.
    if (button == 0 && !shift) {
        // Page turn: click the "<" / ">" buttons drawn over Java's
        // scrollbar zone (x~91, two 12px buttons stacked from y=17).
        if (maxPage() > 0) {
            const int panelX = (width_ - kPanelW * kScale) / 2;
            const int panelY = (height_ - kPanelH * kScale) / 2;
            const int bx = panelX + 91 * kScale;
            const int by = panelY + 17 * kScale;
            if (mouseX >= bx && mouseX < bx + 12 * kScale &&
                mouseY >= by && mouseY < by + 28 * kScale) {
                if (mouseY < by + 14 * kScale) {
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
                // Java WidgetButtonPage: clicking a row selects the
                // recipe (SelectVillagerTradeC2SPacket) — the trade
                // itself completes via the output slot. Auto-fill the
                // escrow inputs from the inventory like a quick-pick.
                recipeIndex_ = row.offerIndex;
                const auto& offer = offers_[row.offerIndex];
                autoFillTradeSlot(0, offer.buy1Item, offer.buy1Count);
                autoFillTradeSlot(1, offer.buy2Item, offer.buy2Count);
                return true;
            }
        }
    }
    // Trade slots: inputs take normal pickup/place clicks; the output
    // slot is take-only (Java TradeOutputSlot). Shift+click quick-moves
    // between the trade inputs and the player inventory.
    {
        const int tradeSlot = tradeSlotAt(mouseX, mouseY);
        if (tradeSlot >= 0) {
            if (shift) {
                if (tradeSlot == 2) takeTradeOutput();
                else quickMoveTradeSlot(tradeSlot);
            } else if (tradeSlot == 2) {
                if (button == 0) takeTradeOutput();
            } else if (button == 0 || button == 1) {
                activateTradeSlot(tradeSlot, button);
            }
            return true;
        }
    }
    // Player inventory slots: left picks/places/swaps, right picks half
    // or places one — same rules as AbstractInventoryScreen::activateSlot.
    // Shift+click quick-moves the stack into the trade input slots.
    if (button == 0 || button == 1 || shift) {
        const int slot = invSlotAt(mouseX, mouseY);
        if (slot >= 0) {
            if (shift) quickMoveInventorySlot(slot);
            else activateInvSlot(slot, button);
            return true;
        }
    }
    return false;
}

bool MerchantScreen::keyPressed(int key) {
    // Q throws one item from the hovered slot (Ctrl+Q throws the whole
    // stack) — Java SlotActionType.THROW. Ignored while the cursor holds
    // a stack, like AbstractInventoryScreen.
    if (key == GLFW_KEY_Q && cursorStack_.isEmpty() &&
        (tradeSlotAt(lastMouseX_, lastMouseY_) >= 0 ||
         invSlotAt(lastMouseX_, lastMouseY_) >= 0)) {
        const bool all =
            Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_CONTROL) ||
            Render::Window::isKeyDownGlobal(GLFW_KEY_RIGHT_CONTROL);
        dropHoveredStack(all);
        return true;
    }
    // Number keys swap the hovered slot with a hotbar slot (Java
    // handleHotbarKeyPressed / SWAP) — ignored while the cursor holds a
    // stack, like AbstractInventoryScreen. Trade input slots swap too.
    if (inventory_ && cursorStack_.isEmpty() &&
        key >= GLFW_KEY_1 && key <= GLFW_KEY_9) {
        const int hotbar = key - GLFW_KEY_1;
        const int tradeSlot = tradeSlotAt(lastMouseX_, lastMouseY_);
        if (tradeSlot >= 0 && tradeSlot <= 1) {
            std::swap(tradeSlots_[tradeSlot],
                      inventory_->main[static_cast<std::size_t>(hotbar)]);
            syncInvSlot(hotbar);
            return true;
        }
        const int slot = invSlotAt(lastMouseX_, lastMouseY_);
        if (slot >= 0) {
            std::swap(inventory_->main[static_cast<std::size_t>(slot)],
                      inventory_->main[static_cast<std::size_t>(hotbar)]);
            syncInvSlot(slot);
            syncInvSlot(hotbar);
            return true;
        }
    }
    if (key == GLFW_KEY_ESCAPE || key == GLFW_KEY_E) {
        // Java ContainerScreen.removed: escrowed trade inputs return to
        // the inventory and a cursor stack drops as an item entity.
        returnTradeItems();
        if (!cursorStack_.isEmpty() && onDropStack_)
            onDropStack_(cursorStack_);
        cursorStack_ = inventory::ItemStack();
        if (onClose_) onClose_();
        return true;
    }
    return Client::Gui::Screen::keyPressed(key);
}

} // namespace Client::Gui::Screens::InGame
