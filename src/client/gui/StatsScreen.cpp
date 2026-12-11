#include "client/gui/StatsScreen.h"

#include "entity/EntityType.h"
#include "inventory/ItemRegistry.h"
#include "stat/Stats.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <cmath>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

std::string translatedWithArgs(const std::string& key,
                               Texts::TranslatableText::Arguments args) {
    return Texts::TranslatableText(key, std::move(args)).getString();
}

// "minecraft:jump" -> "stat.minecraft.jump" (Java Stat/StatType key style).
std::string dottedKey(const std::string& namespaced) {
    std::string key = "stat." + namespaced;
    for (char& c : key) if (c == ':') c = '.';
    return key;
}

std::string statTypeKey(const std::string& typeName) {
    return "stat_type.minecraft." + typeName;
}

constexpr const char* kBackgroundTexture = "minecraft/textures/gui/options_background.png";
constexpr const char* kStatsIconTexture = "minecraft/textures/gui/container/stats_icons.png";
constexpr int kGuiWidth = 854;
constexpr int kGuiHeight = 480;

// Java StatsScreen.ItemStatsListWidget: six stat columns in display order
// {MINED} + {BROKEN, CRAFTED, USED, PICKED_UP, DROPPED}.
const char* const kItemColumns[] = {
    "mined", "broken", "crafted", "used", "picked_up", "dropped",
};
// Java field_18753: stats_icons.png column indices -> u = 18 * index.
const int kItemColumnIcons[] = {3, 4, 1, 2, 5, 6};

int floorDiv(int value, int divisor) {
    int quotient = value / divisor;
    if (value % divisor < 0) --quotient;
    return quotient;
}

// 18x18 blit from stats_icons.png (Java DrawableHelper.blit, top-left UV).
void statsIconBlit(const DrawContext& context, int x, int y, int u, int v) {
    if (context.image) {
        context.image(kStatsIconTexture, x, y, 18, 18, u, v, 18, 18, 128, 128,
                      0xffffffffu);
    }
}

} // namespace

StatsScreen::StatsScreen(BackHandler backHandler, StatsRequestHandler onRequestStats)
    : Screen("gui.stats"), backHandler_(std::move(backHandler)),
      onRequestStats_(std::move(onRequestStats)) {}

void StatsScreen::init(int width, int height) {
    // Java GUI space is 854x480; scale it like the other menu screens.
    uiScale_ = std::max(0.5f, std::min(static_cast<float>(width) / kGuiWidth,
                                     static_cast<float>(height) / kGuiHeight));
    uiWidth_ = static_cast<int>(std::lround(width / uiScale_));
    uiHeight_ = static_cast<int>(std::lround(height / uiScale_));
    buildEntries();
    Screen::init(width, height);
    // Java StatsScreen.init: ask the server for the authoritative stat dump
    // (ClientStatusC2SPacket REQUEST_STATS -> StatisticsS2CPacket).
    if (onRequestStats_) onRequestStats_();
}

void StatsScreen::buildEntries() {
    stat::StatHandler& stats = stat::handler();

    // Java ItemStatsListWidget ctor: union of items with any item stat > 0
    // and blocks (as their items) with mined > 0, in registry order.
    itemRows_.clear();
    for (const auto& def : inventory::ItemRegistry::all()) {
        bool include = false;
        for (int column = 1; column < 6 && !include; ++column) {
            include = stats.get(kItemColumns[column], def.identifier) > 0;
        }
        if (!include && def.block && stats.get("mined", *def.block) > 0) {
            include = true;
        }
        if (include) itemRows_.push_back(def.id);
    }
    std::stable_sort(itemRows_.begin(), itemRows_.end());
    hasItems_ = !itemRows_.empty();

    // Java EntityStatsListWidget ctor: every entity type with killed or
    // killed_by > 0.
    mobRows_.clear();
    for (const auto& entry : entity::EntityTypes::registry().entries()) {
        const int killed = stats.get("killed", entry.identifier);
        const int killedBy = stats.get("killed_by", entry.identifier);
        if (killed <= 0 && killedBy <= 0) continue;
        std::string name = translated("entity." + entry.identifier);
        if (name == "entity." + entry.identifier || name.empty()) {
            name = entry.value.displayName;
        }
        mobRows_.push_back({entry.identifier, std::move(name), killed, killedBy});
    }
    hasMobs_ = !mobRows_.empty();
}

int StatsScreen::itemStatValue(int itemId, int column) const {
    const auto* def = inventory::ItemRegistry::byId(itemId);
    if (!def) return column == 0 ? -1 : 0;
    switch (column) {
    case 0: // MINED is keyed by block; non-placeable items show "-".
        return def->block ? stat::handler().get("mined", *def->block) : -1;
    case 1: return stat::handler().get("broken", def->identifier);
    case 2: return stat::handler().get("crafted", def->identifier);
    case 3: return stat::handler().get("used", def->identifier);
    case 4: return stat::handler().get("picked_up", def->identifier);
    case 5: return stat::handler().get("dropped", def->identifier);
    default: return 0;
    }
}

void StatsScreen::resortItems() {
    if (sortColumn_ < 0) return; // Java: unsorted keeps current order.
    const int column = sortColumn_;
    const int dir = sortDir_;
    std::stable_sort(itemRows_.begin(), itemRows_.end(),
        [this, column, dir](int a, int b) {
            const int va = itemStatValue(a, column);
            const int vb = itemStatValue(b, column);
            const int result = va == vb
                ? (a < b ? -1 : a > b ? 1 : 0)
                : (va < vb ? -1 : 1);
            return dir * result < 0;
        });
}

void StatsScreen::selectTab(Tab tab) {
    tab_ = tab;
    setScroll(scrollAmount()); // re-clamp for the new row height/count
}

DrawContext StatsScreen::virtualContext(const DrawContext& context) const {
    DrawContext scaled = context;
    const float s = uiScale_;
    const int ts = uiTextScale();
    const auto X = [s](int v) { return static_cast<int>(std::lround(v * s)); };
    if (context.fill) {
        scaled.fill = [context, X](int x, int y, int w, int h, unsigned int color) {
            context.fill(X(x), X(y), X(w), X(h), color);
        };
    }
    if (context.image) {
        scaled.image = [context, X](const std::string& asset, int x, int y, int w, int h,
                                    int u, int v, int sw, int sh, int tw, int th,
                                    unsigned int tint) {
            context.image(asset, X(x), X(y), X(w), X(h), u, v, sw, sh, tw, th, tint);
        };
    }
    if (context.blockItem) {
        scaled.blockItem = [context, X](const std::string& top, const std::string& xSide,
                                        const std::string& zSide, int x, int y, int size) {
            context.blockItem(top, xSide, zSide, X(x), X(y), X(size));
        };
    }
    if (context.text) {
        scaled.text = [context, X, ts](const std::string& text, int x, int y,
                                       unsigned int color, bool centered, int scale) {
            context.text(text, X(x), X(y), color, centered, scale * ts);
        };
    }
    if (context.textWidth) {
        scaled.textWidth = [context, s, ts](const std::string& text, int scale) {
            return context.textWidth
                ? static_cast<int>(std::lround(context.textWidth(text, scale * ts) / s))
                : 0;
        };
    }
    if (context.clip) {
        scaled.clip = [context, X](int x, int y, int w, int h) {
            context.clip(X(x), X(y), X(w), X(h));
        };
    }
    if (context.resetClip) {
        scaled.resetClip = context.resetClip;
    }
    return scaled;
}

void StatsScreen::initWidgets() {
    const auto S = [this](double v) { return static_cast<int>(std::lround(v * uiScale_)); };
    const int textScale = uiTextScale();

    // Java StatsScreen.method_2267: General / Items / Mobs tabs + Done.
    auto general = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 - 120), S(uiHeight_ - 52), S(80), S(20),
        translated("stat.generalButton"), [this] { selectTab(Tab::General); });
    general->setTextScale(textScale);
    addButton(general);

    auto items = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 - 40), S(uiHeight_ - 52), S(80), S(20),
        translated("stat.itemsButton"), [this] { selectTab(Tab::Items); });
    items->setTextScale(textScale);
    items->setActive(hasItems_);
    addButton(items);

    auto mobs = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 + 40), S(uiHeight_ - 52), S(80), S(20),
        translated("stat.mobsButton"), [this] { selectTab(Tab::Mobs); });
    mobs->setTextScale(textScale);
    mobs->setActive(hasMobs_);
    addButton(mobs);

    auto done = std::make_shared<ButtonWidget>(
        S(uiWidth_ / 2.0 - 100), S(uiHeight_ - 28), S(200), S(20),
        translated("gui.done"), [this] {
            if (backHandler_) backHandler_();
        });
    done->setTextScale(textScale);
    addButton(done);
}

void StatsScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    const DrawContext virtualDraw = virtualContext(context);

    // Java StatsScreen background: dark textured panel over the whole screen.
    if (virtualDraw.image) {
        for (int y = 0; y < uiHeight_; y += 32) {
            for (int x = 0; x < uiWidth_; x += 32) {
                virtualDraw.image(kBackgroundTexture, x, y,
                                  std::min(32, uiWidth_ - x),
                                  std::min(32, uiHeight_ - y),
                                  0, 0, 16, 16, 16, 16, 0xff202020u);
            }
        }
    } else if (virtualDraw.fill) {
        virtualDraw.fill(0, 0, uiWidth_, uiHeight_, 0xff202020u);
    }

    const double virtualMouseX = mouseX / uiScale_;
    const double virtualMouseY = mouseY / uiScale_;

    renderList(virtualDraw, virtualMouseX, virtualMouseY);

    if (virtualDraw.text) {
        virtualDraw.text(getTitle(), uiWidth_ / 2, 20, 0xffffffffu, true, 1);
    }

    Screen::render(context, mouseX, mouseY);
}

int StatsScreen::rowWidth() const {
    return tab_ == Tab::Items ? 375 : 220;
}

int StatsScreen::scrollbarX() const {
    return tab_ == Tab::Items ? uiWidth_ / 2 + 140 : uiWidth_ / 2 + 124;
}

int StatsScreen::itemHeight() const {
    switch (tab_) {
    case Tab::Items: return 20;
    case Tab::Mobs: return 36;   // Java fontHeight * 4
    case Tab::General: default: return 10;
    }
}

int StatsScreen::rowCount() const {
    switch (tab_) {
    case Tab::Items: return static_cast<int>(itemRows_.size());
    case Tab::Mobs: return static_cast<int>(mobRows_.size());
    case Tab::General: default: return static_cast<int>(stat::customStats().size());
    }
}

int StatsScreen::maxScroll() const {
    return std::max(0, rowCount() * itemHeight() + headerHeight() -
                    (listBottom() - listTop() - 4));
}

void StatsScreen::setScroll(double amount) {
    scroll_[static_cast<int>(tab_)] =
        std::clamp(amount, 0.0, static_cast<double>(maxScroll()));
}

int StatsScreen::rowTop(int index) const {
    return listTop() + 4 - static_cast<int>(scrollAmount()) +
           index * itemHeight() + headerHeight();
}

int StatsScreen::entryIndexAt(double mouseX, double mouseY) const {
    if (mouseY < listTop() || mouseY > listBottom()) return -1;
    const int count = rowCount();
    if (count == 0) return -1;
    const int relY = static_cast<int>(mouseY - (listTop() + 4) + scrollAmount()) -
                     headerHeight();
    const int index = floorDiv(relY, itemHeight());
    if (index < 0 || index >= count) return -1;
    const int top = rowTop(index);
    if (mouseY < top || mouseY >= top + itemHeight()) return -1;
    // Java getEntryAtPosition x bounds: centered rowWidth, left of scrollbar.
    const int left = uiWidth_ / 2 - rowWidth() / 2;
    if (mouseX < left || mouseX > left + rowWidth()) return -1;
    if (mouseX >= scrollbarX()) return -1;
    return index;
}

// Java StatsScreen.ItemStatsListWidget.clickedHeader x zones, relative to
// (rowLeft - 2): column k covers [115 + 40k - 36, 115 + 40k].
int StatsScreen::headerColumnAt(double mouseX) const {
    if (tab_ != Tab::Items) return -1;
    const double rel = mouseX - (uiWidth_ / 2 - rowWidth() / 2);
    for (int k = 0; k < 6; ++k) {
        const double anchor = 115.0 + 40.0 * k;
        if (rel - anchor >= -36.0 && rel - anchor <= 0.0) return k;
    }
    return -1;
}

void StatsScreen::renderList(const DrawContext& context, double mouseX, double mouseY) const {
    const int top = listTop();
    const int bottom = listBottom();
    const int height = bottom - top;
    if (height <= 0) return;

    // EntryListWidget.renderBackground is skipped — the screen background
    // above already covers the list area.

    // renderHoleBackground: 4px black fade at top and bottom edges.
    if (context.fill) {
        for (int i = 0; i < 4; ++i) {
            const unsigned int topAlpha = static_cast<unsigned int>((3 - i) * 85) << 24;
            context.fill(0, top + i, uiWidth_, 1, topAlpha);
            const unsigned int bottomAlpha = static_cast<unsigned int>(i * 85) << 24;
            context.fill(0, bottom - 4 + i, uiWidth_, 1, bottomAlpha);
        }
    }

    if (context.clip) context.clip(0, top, uiWidth_, height);

    const int rowX = rowLeft();
    const int selected = selected_[static_cast<int>(tab_)];
    for (int i = 0; i < rowCount(); ++i) {
        const int y = rowTop(i);
        if (y + itemHeight() < top || y > bottom) continue;

        if (i == selected && context.fill) {
            // Java selection: light outer quad + black inner quad.
            context.fill(uiWidth_ / 2 - rowWidth() / 2, y - 2, rowWidth(), itemHeight(),
                         0xff808080u);
            context.fill(uiWidth_ / 2 - rowWidth() / 2 + 1, y - 1, rowWidth() - 2,
                         itemHeight() - 2, 0xff000000u);
        }

        switch (tab_) {
        case Tab::General: renderGeneralRow(context, i, rowX, y); break;
        case Tab::Items: renderItemRow(context, i, rowX, y); break;
        case Tab::Mobs: renderMobRow(context, i, rowX, y); break;
        }
    }

    // Scrollbar (only when overflowing), same metrics as EntryListWidget.
    const int maxScroll = this->maxScroll();
    if (maxScroll > 0 && context.fill) {
        const int thumbHeight = std::clamp(
            height * height / std::max(1, rowCount() * itemHeight() + headerHeight()),
            32, height - 8);
        const int thumbY = top + static_cast<int>(scrollAmount()) *
            (height - thumbHeight) / maxScroll;
        const int sx = scrollbarX();
        context.fill(sx, top, 6, height, 0xff000000u);
        context.fill(sx, thumbY, 6, thumbHeight, 0xff808080u);
        context.fill(sx, thumbY, 5, thumbHeight - 1, 0xffc0c0c0u);
    }

    if (tab_ == Tab::Items) renderItemsHeader(context, mouseX);

    if (context.resetClip) context.resetClip();
    renderTooltip(context, mouseX, mouseY);
}

void StatsScreen::renderItemsHeader(const DrawContext& context, double mouseX) const {
    if (tab_ != Tab::Items || !context.image) return;
    // Java renderHeader(k=rowLeft, l=top+4-scroll): the header scrolls with
    // the list content.
    const int i = rowLeft();
    const int j = listTop() + 4 - static_cast<int>(scrollAmount());
    if (j + 20 < listTop() || j > listBottom()) return;

    const int hovered = headerColumnAt(mouseX);
    for (int k = 0; k < 6; ++k) {
        // Cell background: u=0, v=0 highlighted / v=18 normal.
        statsIconBlit(context, i + 115 + 40 * k - 18, j + 1,
                      0, hovered == k ? 0 : 18);
    }
    if (sortColumn_ >= 0) {
        // Sort arrow: u=18 (descending) / u=36 (ascending), v=0.
        const int arrowU = sortDir_ == 1 ? 36 : 18;
        statsIconBlit(context, i + 115 + 40 * sortColumn_ - 36, j + 1,
                      arrowU, 0);
    }
    for (int k = 0; k < 6; ++k) {
        const int offset = hovered == k ? 1 : 0;
        statsIconBlit(context, i + 115 + 40 * k - 18 + offset, j + 1 + offset,
                      18 * kItemColumnIcons[k], 18);
    }
}

void StatsScreen::renderGeneralRow(const DrawContext& context, int index,
                                   int rowX, int rowY) const {
    if (!context.text) return;
    const auto& stat = stat::customStats()[static_cast<std::size_t>(index)];
    const std::string name = translated(dottedKey(stat.id));
    context.text(name, rowX + 2, rowY + 1, 0xff777777u, false, 1);

    const int value = stat::handler().getCustom(stat.id);
    const std::string formatted = stat::formatValue(stat.format, value);
    const int valueX = rowX + 2 + 213 -
        (context.textWidth ? context.textWidth(formatted, 1)
                           : static_cast<int>(formatted.size()) * 8);
    context.text(formatted, valueX, rowY + 1,
                 index % 2 == 0 ? 0xffffffffu : 0xff909090u, false, 1);
}

void StatsScreen::renderItemRow(const DrawContext& context, int index,
                                int rowX, int rowY) const {
    const int itemId = itemRows_[static_cast<std::size_t>(index)];

    // Java method_2289: 18x18 slot cell + 16x16 item icon.
    statsIconBlit(context, rowX + 41, rowY + 1, 0, 0);
    const inventory::ItemIcon icon = inventory::iconForItem(itemId);
    if (icon.blockCube && context.blockItem) {
        context.blockItem(icon.block.top, icon.block.xSide, icon.block.zSide,
                          rowX + 42, rowY + 1, 16);
    } else if (!icon.sprite.empty() && context.image) {
        context.image(icon.sprite, rowX + 42, rowY + 2, 16, 16,
                      0, 0, 16, 16, 16, 16, 0xffffffffu);
    } else if (context.builtinItem) {
        context.builtinItem(itemId, rowX + 42, rowY + 2, 16);
    }

    if (!context.text) return;
    const unsigned int color = index % 2 == 0 ? 0xffffffffu : 0xff909090u;
    for (int column = 0; column < 6; ++column) {
        const int value = itemStatValue(itemId, column);
        const std::string text = value < 0 ? "-" : stat::formatValue(stat::Format::Default, value);
        const int anchor = rowX + 115 + 40 * column;
        const int textX = anchor -
            (context.textWidth ? context.textWidth(text, 1)
                               : static_cast<int>(text.size()) * 8);
        context.text(text, textX, rowY + 5, color, false, 1);
    }
}

void StatsScreen::renderMobRow(const DrawContext& context, int index,
                               int rowX, int rowY) const {
    if (!context.text) return;
    const MobRow& row = mobRows_[static_cast<std::size_t>(index)];

    context.text(row.name, rowX + 2, rowY + 1, 0xffffffffu, false, 1);

    // Java EntityStatItem: "killed" / "killed by" sub-lines.
    const std::string killedText = row.killed == 0
        ? translatedWithArgs("stat_type.minecraft.killed.none",
                             {row.name})
        : translatedWithArgs("stat_type.minecraft.killed",
                             {std::to_string(row.killed), row.name});
    const std::string killedByText = row.killedBy == 0
        ? translatedWithArgs("stat_type.minecraft.killed_by.none",
                             {row.name})
        : translatedWithArgs("stat_type.minecraft.killed_by",
                             {row.name, std::to_string(row.killedBy)});

    context.text(killedText, rowX + 12, rowY + 11,
                 row.killed == 0 ? 0xff606060u : 0xff909090u, false, 1);
    context.text(killedByText, rowX + 12, rowY + 21,
                 row.killedBy == 0 ? 0xff606060u : 0xff909090u, false, 1);
}

void StatsScreen::renderTooltip(const DrawContext& context,
                                double mouseX, double mouseY) const {
    if (tab_ != Tab::Items || !context.text) return;
    if (mouseY < listTop() || mouseY > listBottom()) return;

    const int base = (uiWidth_ - rowWidth()) / 2; // Java renderDecorations i.
    std::string tip;
    const int entry = entryIndexAt(mouseX, mouseY);
    if (entry >= 0) {
        if (mouseX < base + 40 || mouseX > base + 40 + 20) return;
        tip = inventory::ItemRegistry::displayNameForId(itemRows_[entry]);
    } else {
        const double rel = mouseX - base;
        for (int k = 0; k < 6; ++k) {
            const double anchor = 115.0 + 40.0 * k;
            if (rel >= anchor - 18.0 && rel <= anchor) {
                tip = translated(statTypeKey(kItemColumns[k]));
                break;
            }
        }
    }
    if (tip.empty()) return;

    const int width = context.textWidth ? context.textWidth(tip, 1)
                                        : static_cast<int>(tip.size()) * 8;
    const int x = static_cast<int>(mouseX) + 12;
    const int y = static_cast<int>(mouseY) - 12;
    if (context.fill) context.fill(x - 3, y - 3, x + width + 3, y + 11, 0xc0000000u);
    context.text(tip, x, y, 0xffffffffu, false, 1);
}

bool StatsScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (button != 0) return Screen::mouseClicked(mouseX, mouseY, button);

    const double vx = mouseX / uiScale_;
    const double vy = mouseY / uiScale_;
    if (vy >= listTop() && vy <= listBottom() && vx >= 0 && vx < uiWidth_) {
        const int entry = entryIndexAt(vx, vy);
        if (entry >= 0) {
            selected_[static_cast<int>(tab_)] = entry;
            return true;
        }
        // Java clickedHeader: sort-column zones, no y check inside the list.
        const int column = headerColumnAt(vx);
        if (column >= 0) {
            if (sortColumn_ != column) {
                sortColumn_ = column;
                sortDir_ = -1;
            } else if (sortDir_ == -1) {
                sortDir_ = 1;
            } else {
                sortColumn_ = -1;
                sortDir_ = 0;
            }
            resortItems();
            return true;
        }
        return true;
    }

    return Screen::mouseClicked(mouseX, mouseY, button);
}

bool StatsScreen::mouseScrolled(double amount) {
    const int height = itemHeight();
    if (height <= 0 || rowCount() == 0) return false;
    setScroll(scrollAmount() - amount * height / 2.0);
    return true;
}

bool StatsScreen::keyPressed(int key) {
    if (key == 256) { // ESC — Java Screen.keyPressed closes to parent.
        if (backHandler_) backHandler_();
        return true;
    }
    return Screen::keyPressed(key);
}

} // namespace Client::Gui
