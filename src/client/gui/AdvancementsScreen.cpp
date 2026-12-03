#include "client/gui/AdvancementsScreen.h"

#include "client/gui/screen/ingame/AbstractInventoryScreen.h"
#include "util/text/TextPackage.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <unordered_map>

namespace Client::Gui {
namespace {

// Texture assets (all 256x256 except noted).
constexpr const char* kWindowTexture =
    "minecraft/textures/gui/advancements/window.png";
constexpr const char* kTabsTexture =
    "minecraft/textures/gui/advancements/tabs.png";
constexpr const char* kWidgetsTexture =
    "minecraft/textures/gui/advancements/widgets.png";
constexpr const char* kMissingTexture =
    "minecraft/textures/misc/unknown_pack.png"; // 128x128

// Java layout constants (GUI pixels).
constexpr int kWindowW = 252;
constexpr int kWindowH = 140;
constexpr int kTreeOffX = 9;
constexpr int kTreeOffY = 18;
constexpr int kTreeW = 234;
constexpr int kTreeH = 113;
constexpr int kFontHeight = 9; // TextRenderer.fontHeight

// AdvancementTabType sprite metrics in tabs.png.
struct TabTypeMetrics {
    int u, v, w, h, count;
};
constexpr TabTypeMetrics kTabTypes[4] = {
    {0, 0, 28, 32, 8},    // ABOVE
    {84, 0, 28, 32, 8},   // BELOW
    {0, 64, 32, 28, 5},   // LEFT
    {96, 64, 32, 28, 5},  // RIGHT
};

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

// JSON text component -> §-formatted string (same helper as InGameScreen).
std::string componentToFormatted(const std::string& json) {
    if (json.empty()) return {};
    try {
        if (const auto component = Texts::Text::Serializer::fromJson(json))
            return component->asFormattedString();
    } catch (...) {
    }
    return json;
}

// "minecraft:advancements/backgrounds/stone.png" -> asset path.
std::string identifierToAsset(const std::string& id) {
    const std::size_t colon = id.find(':');
    if (colon == std::string::npos) return id;
    return id.substr(0, colon) + "/" + id.substr(colon + 1);
}

// ---- virtual-space draw helpers (coordinates are GUI pixels) ----

void fillRect(const DrawContext& c, int x, int y, int w, int h, unsigned int color) {
    if (c.fill && w > 0 && h > 0) c.fill(x, y, w, h, color);
}
// Java DrawableHelper.fill(x1,y1,x2,y2): fills [min,max) on both axes.
void javaFill(const DrawContext& c, int x1, int y1, int x2, int y2,
              unsigned int color) {
    fillRect(c, std::min(x1, x2), std::min(y1, y2),
             std::abs(x2 - x1), std::abs(y2 - y1), color);
}
// Java hLine(i,j,k): horizontal run at y=k covering x in [min(i,j), max(i,j)].
void hLine(const DrawContext& c, int x1, int x2, int y, unsigned int color) {
    javaFill(c, std::min(x1, x2), y, std::max(x1, x2) + 1, y + 1, color);
}
// Java vLine(i,j,k): vertical run at x=i covering y in (min(j,k), max(j,k)).
void vLine(const DrawContext& c, int x, int y1, int y2, unsigned int color) {
    javaFill(c, x, std::min(y1, y2) + 1, x + 1, std::max(y1, y2), color);
}

// widgets.png / tabs.png / window.png are 256x256.
void blitGui(const DrawContext& c, const std::string& texture, int x, int y,
             int w, int h, int u, int v) {
    if (c.image)
        c.image(texture, x, y, w, h, u, v, w, h, 256, 256, 0xffffffffu);
}

int textWidthOf(const DrawContext& c, const std::string& text) {
    return c.textWidth ? c.textWidth(text, 1) : static_cast<int>(text.size()) * 8;
}

// Byte-step that never splits a §-format sequence (0xC2 0xA7 <code>) or a
// UTF-8 multi-byte character.
std::size_t charStep(const std::string& text, std::size_t i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c == 0xC2 && i + 2 < text.size() &&
        static_cast<unsigned char>(text[i + 1]) == 0xA7)
        return 3; // § + code
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    if ((c & 0xF8) == 0xF0) return 4;
    return 1;
}

// Java TextRenderer.trimToWidth(text, 163).
std::string trimToWidth(const std::string& text, int maxWidth,
                        const DrawContext& c) {
    if (textWidthOf(c, text) <= maxWidth) return text;
    std::size_t end = 0;
    for (std::size_t i = 0; i < text.size();) {
        const std::size_t step = charStep(text, i);
        if (textWidthOf(c, text.substr(0, i + step)) > maxWidth) break;
        i += step;
        end = i;
    }
    return text.substr(0, end);
}

// Width of one "character" for the wrap algorithm: §-sequences are zero,
// everything else is measured as a single unit through textWidth.
float unitWidth(const DrawContext& c, const std::string& unit) {
    return static_cast<float>(textWidthOf(c, unit));
}

// Java TextRenderer.getCharacterCountForWidth, iterating byte units while
// treating §-sequences atomically (they carry zero width).
int charCountForWidth(const std::string& text, int maxWidth,
                      const DrawContext& c) {
    const int limit = std::max(1, maxWidth);
    const int len = static_cast<int>(text.size());
    float width = 0.0f;
    int lastSpace = -1;
    bool firstGlyph = true;
    int k = 0;
    while (k < len) {
        const std::size_t step = charStep(text, static_cast<std::size_t>(k));
        const std::string unit = text.substr(static_cast<std::size_t>(k), step);
        const bool isFormat = step == 3 && unit[0] == static_cast<char>(0xC2);
        if (!isFormat) {
            const char ch = unit[0];
            if (ch == '\n') {
                // Java breaks the loop with l = position of the newline.
                lastSpace = k;
                k += static_cast<int>(step);
                break;
            }
            if (ch == ' ') lastSpace = k;
            if (width != 0.0f) firstGlyph = false;
            width += unitWidth(c, unit);
        }
        k += static_cast<int>(step);
        if (width > static_cast<float>(limit)) {
            if (!firstGlyph) break;
            ++k;
            break;
        }
    }
    if (k != len && lastSpace != -1 && lastSpace < k) return lastSpace;
    return k;
}

// Active §-color at the end of a wrapped piece, carried to the next line
// like Java's Formatting.getFormatAtEnd (only color codes affect us).
std::string formatAtEnd(const std::string& text) {
    char active = 0;
    for (std::size_t i = 0; i + 2 < text.size();) {
        if (static_cast<unsigned char>(text[i]) == 0xC2 &&
            static_cast<unsigned char>(text[i + 1]) == 0xA7) {
            const char code = text[i + 2];
            if (code == 'r') active = 0;
            else if ((code >= '0' && code <= '9') ||
                     (code >= 'a' && code <= 'f')) active = code;
            i += 3;
        } else {
            ++i;
        }
    }
    if (!active) return {};
    std::string out;
    out += static_cast<char>(0xC2);
    out += static_cast<char>(0xA7);
    out += active;
    return out;
}

// Java TextRenderer.wrapStringToWidthAsList.
std::vector<std::string> wrapText(const std::string& text, int maxWidth,
                                  const DrawContext& c) {
    std::vector<std::string> lines;
    if (text.empty()) return lines;
    std::string remaining = text;
    while (!remaining.empty()) {
        const int count = charCountForWidth(remaining, maxWidth, c);
        if (static_cast<int>(remaining.size()) <= count) {
            lines.push_back(remaining);
            break;
        }
        const std::string piece = remaining.substr(0, static_cast<std::size_t>(count));
        const char brk = remaining[static_cast<std::size_t>(count)];
        const bool skip = brk == ' ' || brk == '\n';
        remaining = formatAtEnd(piece) +
                    remaining.substr(static_cast<std::size_t>(count) + (skip ? 1 : 0));
        lines.push_back(piece);
    }
    return lines;
}

// Java AdvancementWidget.method_2330: word wrap with the two re-wrap
// heuristics that reduce ragged right edges.
std::vector<std::string> wrapDescription(const std::string& text, int width,
                                         const DrawContext& c) {
    if (text.empty()) return {};
    std::vector<std::string> list = wrapText(text, width, c);
    if (list.size() < 2) return list;

    const std::string& first = list[0];
    const std::string& second = list[1];
    const std::size_t space = second.find(' ');
    const std::string secondHead = second.substr(0, space);
    const int merged = textWidthOf(c, first + " " + secondHead);
    if (merged - width <= 10) return wrapText(text, merged, c);

    // field_2708 "(.+) \S+": group(1) is `first` minus its last " word";
    // the tail must be a non-empty run of non-space characters.
    const std::size_t lastSpace = first.rfind(' ');
    if (lastSpace != std::string::npos && lastSpace > 0 &&
        lastSpace + 1 < first.size()) {
        const std::string head = first.substr(0, lastSpace);
        if (width - textWidthOf(c, head) <= 10)
            return wrapText(text, textWidthOf(c, head), c);
    }
    return list;
}

// Java AdvancementWidget.method_2324 + method_2321: nine-slice box using
// widgets.png region u[0,200] v[52,78] with a 10px border.
void drawWidgetBox(const DrawContext& c, int x, int y, int w, int h) {
    constexpr int border = 10;
    // Corners.
    blitGui(c, kWidgetsTexture, x, y, border, border, 0, 52);
    blitGui(c, kWidgetsTexture, x + w - border, y, border, border, 190, 52);
    blitGui(c, kWidgetsTexture, x, y + h - border, border, border, 0, 68);
    blitGui(c, kWidgetsTexture, x + w - border, y + h - border, border, border, 190, 68);
    // Edges + center, tiled like method_2321.
    auto tile = [&](int dx, int dy, int dw, int dh, int u, int v, int tileW, int tileH) {
        for (int q = 0; q < dw; q += tileW) {
            const int sx = std::min(tileW, dw - q);
            for (int t = 0; t < dh; t += tileH) {
                const int sy = std::min(tileH, dh - t);
                blitGui(c, kWidgetsTexture, x + dx + q, y + dy + t, sx, sy, u, v);
            }
        }
    };
    tile(border, 0, w - 2 * border, border, 10, 52, 180, 26);          // top
    tile(border, h - border, w - 2 * border, border, 10, 68, 180, 26); // bottom
    // Side/center strips repeat a 6px-tall source row (Java o-m-m = 26-20).
    tile(0, border, border, h - 2 * border, 0, 62, 200, 6);            // left
    tile(border, border, w - 2 * border, h - 2 * border, 10, 62, 180, 6); // center
    tile(w - border, border, border, h - 2 * border, 190, 62, 200, 6); // right
}

} // namespace

AdvancementsScreen::AdvancementsScreen(std::shared_ptr<AdvancementStore> store,
                                       int guiScale, BackHandler backHandler,
                                       TabSelectHandler onSelectTab)
    : Screen("gui.advancements"), store_(std::move(store)),
      backHandler_(std::move(backHandler)),
      onSelectTab_(std::move(onSelectTab)), guiScale_(guiScale) {}

void AdvancementsScreen::init(int width, int height) {
    // Same GUI scale resolution as GameMenuScreen: explicit guiScale, else
    // the Java automatic scale reduced by one step for readability.
    const int javaScale = std::max(1, std::min(width / 320, height / 240));
    const int autoScale = std::max(1, (javaScale * 3) / 4);
    const int scale = std::max(1, guiScale_ > 0 ? guiScale_ : autoScale);
    uiScale_ = static_cast<float>(scale);
    uiWidth_ = width / scale;
    uiHeight_ = height / scale;
    Screen::init(width, height);
}

void AdvancementsScreen::rebuild(const DrawContext& c) {
    // Preserve scroll/selection across rebuilds — progress packets bump the
    // store version but must not reset the player's view (Java keeps widget
    // state; only tab membership changes rebuild it).
    std::unordered_map<std::string, std::pair<double, double>> savedScroll;
    std::unordered_map<std::string, bool> savedInit;
    std::unordered_map<std::string, float> savedFade;
    std::string selectedRoot;
    if (selectedTab_ >= 0 && selectedTab_ < static_cast<int>(tabs_.size()))
        selectedRoot = tabs_[selectedTab_].rootId;
    for (const auto& tab : tabs_) {
        savedScroll[tab.rootId] = {tab.scrollX, tab.scrollY};
        savedInit[tab.rootId] = tab.scrollInitialized;
        savedFade[tab.rootId] = tab.hoverFade;
    }
    tabs_.clear();
    selectedTab_ = -1;
    if (!store_) { builtVersion_ = store_ ? store_->version : 0; return; }

    // Roots = displayed advancements with no parent, in registry order.
    // AdvancementTab.create assigns tab types strictly sequentially:
    // ABOVE x8, BELOW x8, LEFT x5, RIGHT x5 (26 tabs max).
    std::vector<const AdvancementStore::Entry*> roots;
    for (const auto& id : store_->order) {
        const auto& entry = store_->advancements.at(id);
        if (entry.def.hasDisplay && entry.def.parentId.empty())
            roots.push_back(&entry);
    }

    for (std::size_t index = 0; index < roots.size() && index < 26; ++index) {
        int type = 0;
        int typeIndex = static_cast<int>(index);
        for (int t = 0; t < 4; ++t) {
            if (typeIndex < kTabTypes[t].count) { type = t; break; }
            typeIndex -= kTabTypes[t].count;
        }
        if (typeIndex >= kTabTypes[type].count) continue; // unreachable

        Tab tab;
        tab.rootId = roots[index]->id;
        tab.rootEntry = roots[index];
        tab.type = type;
        tab.indexInType = typeIndex;

        // Widgets: every displayed advancement whose ancestor chain reaches
        // this root (Java onDependentAdded -> getTab walks to the root).
        for (const auto& id : store_->order) {
            const auto& entry = store_->advancements.at(id);
            if (!entry.def.hasDisplay) continue;
            const AdvancementStore::Entry* cur = &entry;
            const AdvancementStore::Entry* shownParent = nullptr;
            bool inTab = false;
            for (int guard = 0; guard < 64 && cur; ++guard) {
                if (cur->id == tab.rootId) { inTab = true; break; }
                if (cur->def.parentId.empty()) break;
                const auto it = store_->advancements.find(cur->def.parentId);
                if (it == store_->advancements.end()) break;
                cur = &it->second;
                if (cur->def.hasDisplay && !shownParent) shownParent = cur;
            }
            if (!inTab) continue;

            auto node = std::make_unique<WidgetNode>();
            node->entry = &entry;
            node->xPos = static_cast<int>(std::floor(entry.def.display.x * 28.0f));
            node->yPos = static_cast<int>(std::floor(entry.def.display.y * 27.0f));
            // Layout (AdvancementWidget ctor).
            node->title = trimToWidth(
                componentToFormatted(entry.def.display.titleJson), 163, c);
            // Java Advancement.getRequirementCount() = requirements.length.
            const int reqRows = static_cast<int>(entry.def.requirements.size());
            const int digits = reqRows > 0
                ? static_cast<int>(std::log10(static_cast<double>(reqRows))) + 1 : 1;
            const int fracSpace = reqRows > 1
                ? textWidthOf(c, "  ") + textWidthOf(c, "0") * digits * 2 +
                      textWidthOf(c, "/")
                : 0;
            int width = 29 + textWidthOf(c, node->title) + fracSpace;
            node->descLines = wrapDescription(
                componentToFormatted(entry.def.display.descriptionJson), width, c);
            for (const auto& line : node->descLines)
                width = std::max(width, textWidthOf(c, line));
            node->barWidth = width + 3 + 5;
            node->fraction = entry.progress.empty()
                ? std::string{}
                : AdvancementStore::progressFractionLabel(entry);
            node->fracWidth = node->fraction.empty()
                ? 0 : textWidthOf(c, node->fraction);

            tab.storage.push_back(std::move(node));
        }

        // Index widgets by id, then resolve parents (nearest displayed
        // ancestor that is also a widget of this tab).
        std::unordered_map<std::string, WidgetNode*> byId;
        for (auto& up : tab.storage) byId[up->entry->id] = up.get();
        tab.widgets.reserve(tab.storage.size());
        tab.minX = std::numeric_limits<int>::max();
        tab.maxX = std::numeric_limits<int>::min();
        tab.minY = std::numeric_limits<int>::max();
        tab.maxY = std::numeric_limits<int>::min();
        for (auto& up : tab.storage) {
            WidgetNode* node = up.get();
            tab.widgets.push_back(node);
            // Parent: walk ancestors skipping display-less entries.
            const AdvancementStore::Entry* cur = node->entry;
            for (int guard = 0; guard < 64; ++guard) {
                if (cur->def.parentId.empty()) break;
                const auto it = store_->advancements.find(cur->def.parentId);
                if (it == store_->advancements.end()) break;
                cur = &it->second;
                if (!cur->def.hasDisplay) continue;
                const auto bit = byId.find(cur->id);
                if (bit != byId.end()) {
                    node->parent = bit->second;
                    bit->second->children.push_back(node);
                }
                break;
            }
            // Bounds (AdvancementTab.method_2319): x, x+28, y, y+27.
            tab.minX = std::min(tab.minX, node->xPos);
            tab.maxX = std::max(tab.maxX, node->xPos + 28);
            tab.minY = std::min(tab.minY, node->yPos);
            tab.maxY = std::max(tab.maxY, node->yPos + 27);
        }
        // DFS preorder from the root widget (Java method_2323/2325 recurse
        // through children); orphans append at the end defensively.
        std::vector<WidgetNode*> ordered;
        std::vector<WidgetNode*> stack;
        if (!tab.widgets.empty()) {
            // Root widget = the one whose entry is the tab root.
            WidgetNode* rootWidget = nullptr;
            for (WidgetNode* w : tab.widgets)
                if (w->entry->id == tab.rootId) { rootWidget = w; break; }
            tab.rootWidget = rootWidget;
            if (rootWidget) {
                // Iterative preorder (root first, then children in order).
                ordered.push_back(rootWidget);
                std::vector<WidgetNode*> callStack{rootWidget};
                std::vector<std::size_t> childIdx(1, 0);
                while (!callStack.empty()) {
                    WidgetNode* w = callStack.back();
                    if (childIdx.back() < w->children.size()) {
                        WidgetNode* child = w->children[childIdx.back()++];
                        ordered.push_back(child);
                        callStack.push_back(child);
                        childIdx.push_back(0);
                    } else {
                        callStack.pop_back();
                        childIdx.pop_back();
                    }
                }
            }
            for (WidgetNode* w : tab.widgets)
                if (std::find(ordered.begin(), ordered.end(), w) == ordered.end())
                    ordered.push_back(w);
        }
        tab.drawOrder = std::move(ordered);

        // Restore preserved state.
        const auto si = savedScroll.find(tab.rootId);
        if (si != savedScroll.end()) {
            tab.scrollX = si->second.first;
            tab.scrollY = si->second.second;
        }
        tab.scrollInitialized = savedInit[tab.rootId];
        tab.hoverFade = savedFade[tab.rootId];
        tabs_.push_back(std::move(tab));
    }

    // Selection: keep the previous tab when it still exists, else follow the
    // server-selected tab, else the first tab (Java init() behaviour).
    int want = -1;
    if (!selectedRoot.empty()) {
        for (int i = 0; i < static_cast<int>(tabs_.size()); ++i)
            if (tabs_[i].rootId == selectedRoot) { want = i; break; }
    }
    if (want < 0 && store_ && !store_->selectedTab.empty()) {
        for (int i = 0; i < static_cast<int>(tabs_.size()); ++i)
            if (tabs_[i].rootId == store_->selectedTab) { want = i; break; }
    }
    if (want < 0 && !tabs_.empty()) want = 0;
    selectedTab_ = want;
    builtVersion_ = store_->version;
}

void AdvancementsScreen::selectTab(int index, bool notify) {
    if (index < 0 || index >= static_cast<int>(tabs_.size())) return;
    selectedTab_ = index;
    if (notify && onSelectTab_)
        onSelectTab_(true, tabs_[index].rootId);
}

int AdvancementsScreen::tabAt(double mouseX, double mouseY) const {
    // Java method_2303: hit rect = window origin + type offset, size w x h.
    for (int i = 0; i < static_cast<int>(tabs_.size()); ++i) {
        const Tab& tab = tabs_[i];
        const TabTypeMetrics& m = kTabTypes[tab.type];
        int ox = 0, oy = 0;
        switch (tab.type) {
        case 0: case 1: ox = (m.w + 4) * tab.indexInType; break;
        case 2: ox = -m.w + 4; break;
        case 3: ox = 248; break;
        }
        switch (tab.type) {
        case 0: oy = -m.h + 4; break;
        case 1: oy = 136; break;
        case 2: case 3: oy = m.h * tab.indexInType; break;
        }
        const double x = (uiWidth_ - kWindowW) / 2.0 + ox;
        const double y = (uiHeight_ - kWindowH) / 2.0 + oy;
        if (mouseX > x && mouseX < x + m.w && mouseY > y && mouseY < y + m.h)
            return i;
    }
    return -1;
}

void AdvancementsScreen::scrollTab(Tab& tab, double dx, double dy) {
    // Java AdvancementTab.method_2313.
    if (tab.maxX - tab.minX > kTreeW)
        tab.scrollX = std::clamp(tab.scrollX + dx,
                                 static_cast<double>(-(tab.maxX - kTreeW)), 0.0);
    if (tab.maxY - tab.minY > kTreeH)
        tab.scrollY = std::clamp(tab.scrollY + dy,
                                 static_cast<double>(-(tab.maxY - kTreeH)), 0.0);
}

void AdvancementsScreen::drawTree(const DrawContext& c, Tab& tab, int treeX,
                                  int treeY, double vmx, double vmy) {
    // First display centres the content (Java field_2683 one-shot init).
    if (!tab.scrollInitialized) {
        tab.scrollX = 117 - (tab.maxX + tab.minX) / 2;
        tab.scrollY = 56 - (tab.maxY + tab.minY) / 2;
        tab.scrollInitialized = true;
    }
    const int i = static_cast<int>(std::floor(tab.scrollX));
    const int j = static_cast<int>(std::floor(tab.scrollY));

    // Tree viewport background (tree-space -> screen offset applied here).
    javaFill(c, treeX, treeY, treeX + kTreeW, treeY + kTreeH, 0xff000000u);

    // Tiled background: the display's background texture, or the missing
    // texture. Each 16x16 tile shows the WHOLE texture (Java blit with
    // texWidth=texHeight=16 samples UV 0..1).
    const auto& disp = tab.rootEntry->def.display;
    std::string bgAsset;
    int bgSize = 16;
    if (disp.hasBackground && !disp.background.empty()) {
        bgAsset = identifierToAsset(disp.background);
    } else {
        bgAsset = kMissingTexture;
        bgSize = 128;
    }
    const int k = i % 16;
    const int l = j % 16;
    for (int m = -1; m <= 15; ++m) {
        for (int n = -1; n <= 8; ++n) {
            if (c.image)
                c.image(bgAsset, treeX + k + 16 * m, treeY + l + 16 * n,
                        16, 16, 0, 0, bgSize, bgSize, bgSize, bgSize,
                        0xffffffffu);
        }
    }

    auto connector = [&](const WidgetNode& node, bool core) {
        const WidgetNode* p = node.parent;
        if (!p) return;
        const int pk = i + p->xPos + 13;
        const int pl = i + p->xPos + 26 + 4;
        const int pm = j + p->yPos + 13;
        const int nk = i + node.xPos + 13;
        const int nm = j + node.yPos + 13;
        const unsigned int col = core ? 0xffffffffu : 0xff000000u;
        if (!core) {
            hLine(c, treeX + pl, treeX + pk, treeY + pm - 1, col);
            hLine(c, treeX + pl + 1, treeX + pk, treeY + pm, col);
            hLine(c, treeX + pl, treeX + pk, treeY + pm + 1, col);
            hLine(c, treeX + nk, treeX + pl - 1, treeY + nm - 1, col);
            hLine(c, treeX + nk, treeX + pl - 1, treeY + nm, col);
            hLine(c, treeX + nk, treeX + pl - 1, treeY + nm + 1, col);
            vLine(c, treeX + pl - 1, treeY + nm, treeY + pm, col);
            vLine(c, treeX + pl + 1, treeY + nm, treeY + pm, col);
        } else {
            hLine(c, treeX + pl, treeX + pk, treeY + pm, col);
            hLine(c, treeX + nk, treeX + pl, treeY + nm, col);
            vLine(c, treeX + pl, treeY + nm, treeY + pm, col);
        }
    };
    for (const WidgetNode* w : tab.drawOrder) connector(*w, false);
    for (const WidgetNode* w : tab.drawOrder) connector(*w, true);

    // Nodes (method_2325): frame + icon for visible widgets.
    const double relX = vmx - treeX;
    const double relY = vmy - treeY;
    for (const WidgetNode* w : tab.drawOrder) {
        const auto& def = w->entry->def;
        const auto& d = def.display;
        const bool hasProgress = !w->entry->progress.empty();
        const bool done = hasProgress && AdvancementStore::isComplete(*w->entry);
        if (d.hidden && !done) continue;
        const int nx = treeX + i + w->xPos;
        const int ny = treeY + j + w->yPos;
        if (nx < treeX - 40 || nx > treeX + kTreeW + 40 ||
            ny < treeY - 40 || ny > treeY + kTreeH + 40)
            continue;
        const float frac = hasProgress
            ? AdvancementStore::progressFraction(*w->entry) : 0.0f;
        const int status = frac >= 1.0f ? 0 : 1; // OBTAINED / UNOBTAINED
        const int frameU = d.frame * 26;         // TASK 0, CHALLENGE 26, GOAL 52
        blitGui(c, kWidgetsTexture, nx + 3, ny, 26, 26, frameU, 128 + status * 26);
        Screens::InGame::AbstractInventoryScreen::drawItemIcon(
            c, d.icon, nx + 8, ny + 5, 16);
    }

    // Hover pass (method_2314): fade the tree, then widget tooltip.
    const int relMouseX = static_cast<int>(relX);
    const int relMouseY = static_cast<int>(relY);
    bool hovering = false;
    const WidgetNode* hovered = nullptr;
    if (relMouseX > 0 && relMouseX < kTreeW && relMouseY > 0 &&
        relMouseY < kTreeH) {
        for (const WidgetNode* w : tab.widgets) {
            const auto& d = w->entry->def.display;
            const bool hasProgress = !w->entry->progress.empty();
            const bool done = hasProgress && AdvancementStore::isComplete(*w->entry);
            if (d.hidden && !done) continue;
            const int mx = i + w->xPos;
            const int my = j + w->yPos;
            if (relMouseX >= mx && relMouseX <= mx + 26 &&
                relMouseY >= my && relMouseY <= my + 26) {
                hovering = true;
                hovered = w;
                break;
            }
        }
    }
    tab.hoverFade = hovering
        ? std::clamp(tab.hoverFade + 0.02f, 0.0f, 0.3f)
        : std::clamp(tab.hoverFade - 0.04f, 0.0f, 1.0f);
    if (tab.hoverFade > 0.0f) {
        const unsigned int alpha =
            static_cast<unsigned int>(tab.hoverFade * 255.0f) << 24;
        javaFill(c, treeX, treeY, treeX + kTreeW, treeY + kTreeH, alpha);
    }
    if (hovered)
        drawWidgetTooltip(c, *hovered, i, j,
                          static_cast<int>((uiWidth_ - kWindowW) / 2),
                          uiWidth_);
}

void AdvancementsScreen::drawWidgetTooltip(const DrawContext& c,
                                           const WidgetNode& node,
                                           int scrollX, int scrollY, int winX,
                                           int screenWidth) const {
    const int treeX = static_cast<int>((uiWidth_ - kWindowW) / 2) + kTreeOffX;
    const int treeY = static_cast<int>((uiHeight_ - kWindowH) / 2) + kTreeOffY;
    const auto& def = node.entry->def;
    const auto& d = def.display;
    const bool hasProgress = !node.entry->progress.empty();
    const float g = hasProgress ? AdvancementStore::progressFraction(*node.entry)
                                : 0.0f;
    const std::string frac = hasProgress
        ? AdvancementStore::progressFractionLabel(*node.entry) : std::string{};
    const int fracW = frac.empty() ? 0 : textWidthOf(c, frac);

    // Java method_2331.
    const bool flipLeft =
        winX + scrollX + node.xPos + node.barWidth + 26 >= screenWidth;
    const bool flipUp =
        kTreeH - scrollY - node.yPos - 26 <=
        6 + static_cast<int>(node.descLines.size()) * kFontHeight;

    int filled = static_cast<int>(std::floor(g * node.barWidth));
    int statusA = 1, statusB = 1, statusC = 1; // UNOBTAINED
    if (g >= 1.0f) {
        filled = node.barWidth / 2;
        statusA = statusB = statusC = 0;
    } else if (filled < 2) {
        filled = node.barWidth / 2;
    } else if (filled > node.barWidth - 2) {
        filled = node.barWidth / 2;
        statusA = statusB = 0;
        statusC = 1;
    } else {
        statusA = 0;
        statusB = statusC = 1;
    }
    const int rest = node.barWidth - filled;
    const int p = scrollY + node.yPos; // tree-space y of the node row
    const int q = flipLeft ? scrollX + node.xPos - node.barWidth + 26 + 6
                           : scrollX + node.xPos;
    const int boxH = 32 + static_cast<int>(node.descLines.size()) * kFontHeight;

    if (!node.descLines.empty()) {
        const int boxY = flipUp ? p + 26 - boxH : p;
        drawWidgetBox(c, treeX + q, treeY + boxY, node.barWidth, boxH);
    }
    // Progress bar (two sprite segments).
    blitGui(c, kWidgetsTexture, treeX + q, treeY + p, filled, 26, 0, statusA * 26);
    if (rest > 0)
        blitGui(c, kWidgetsTexture, treeX + q + filled, treeY + p, rest, 26,
                200 - rest, statusB * 26);
    // Node frame over the bar.
    const int frameU = d.frame * 26;
    blitGui(c, kWidgetsTexture, treeX + scrollX + node.xPos + 3,
            treeY + scrollY + node.yPos, 26, 26, frameU, 128 + statusC * 26);
    // Title + fraction.
    const int titleY = scrollY + node.yPos + 9;
    if (flipLeft) {
        if (c.text) c.text(node.title, treeX + q + 5, treeY + titleY,
                           0xffffffffu, false, 1);
        if (!frac.empty() && c.text)
            c.text(frac, treeX + scrollX + node.xPos - fracW, treeY + titleY,
                   0xffffffffu, false, 1);
    } else {
        if (c.text) c.text(node.title, treeX + scrollX + node.xPos + 32,
                           treeY + titleY, 0xffffffffu, false, 1);
        if (!frac.empty() && c.text)
            c.text(frac, treeX + scrollX + node.xPos + node.barWidth - fracW - 5,
                   treeY + titleY, 0xffffffffu, false, 1);
    }
    // Description lines.
    for (std::size_t s = 0; s < node.descLines.size(); ++s) {
        int lx = treeX + q + 5;
        int ly;
        if (flipUp)
            ly = treeY + p + 26 - boxH + 7 + static_cast<int>(s) * kFontHeight;
        else
            ly = treeY + scrollY + node.yPos + 9 + 17 + static_cast<int>(s) * kFontHeight;
        if (c.text) c.text(node.descLines[s], lx, ly, 0xffaaaaaau, false, 1);
    }
    // Icon.
    Screens::InGame::AbstractInventoryScreen::drawItemIcon(
        c, d.icon, treeX + scrollX + node.xPos + 8, treeY + scrollY + node.yPos + 5,
        16);
}

void AdvancementsScreen::drawTabTooltip(const DrawContext& c, const Tab& tab,
                                        double mouseX, double mouseY) const {
    // Vanilla renderTooltip: dark box + white title text.
    const std::string title = tab.rootEntry && tab.rootEntry->def.hasDisplay
        ? componentToFormatted(tab.rootEntry->def.display.titleJson)
        : tab.rootId;
    const int w = textWidthOf(c, title);
    const int tx = static_cast<int>(mouseX) + 12;
    const int ty = static_cast<int>(mouseY) - 12;
    javaFill(c, tx - 3, ty - 4, tx + w + 3, ty + kFontHeight + 3, 0xf0100010u);
    if (c.text) c.text(title, tx, ty, 0xffffffffu, false, 1);
}

DrawContext AdvancementsScreen::virtualContext(const DrawContext& context) const {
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
    if (context.resetClip) scaled.resetClip = context.resetClip;
    return scaled;
}

void AdvancementsScreen::render(const DrawContext& context, double mouseX,
                                double mouseY) {
    DrawContext c = virtualContext(context);
    if (store_ && store_->version != builtVersion_) rebuild(c);
    // Java init() reports the initially selected tab once (OPENED_TAB).
    if (!initialTabSent_ && selectedTab_ >= 0 &&
        selectedTab_ < static_cast<int>(tabs_.size())) {
        initialTabSent_ = true;
        if (onSelectTab_) onSelectTab_(true, tabs_[selectedTab_].rootId);
    }
    const double vmx = mouseX / uiScale_;
    const double vmy = mouseY / uiScale_;

    // Screen background: same translucent gradient as the pause menu.
    javaFill(c, 0, 0, uiWidth_, uiHeight_ / 2, 0xc0101010u);
    javaFill(c, 0, uiHeight_ / 2, uiWidth_, uiHeight_, 0xe0202020u);

    const int winX = static_cast<int>((uiWidth_ - kWindowW) / 2);
    const int winY = static_cast<int>((uiHeight_ - kWindowH) / 2);
    const int treeX = winX + kTreeOffX;
    const int treeY = winY + kTreeOffY;

    // 1. Advancement tree (or the empty-state hint).
    if (selectedTab_ >= 0 && selectedTab_ < static_cast<int>(tabs_.size())) {
        drawTree(c, tabs_[selectedTab_], treeX, treeY, vmx, vmy);
    } else {
        javaFill(c, treeX, treeY, treeX + kTreeW, treeY + kTreeH, 0xff000000u);
        const std::string empty = translated("advancements.empty");
        if (c.text) {
            c.text(empty, treeX + kTreeW / 2 - textWidthOf(c, empty) / 2,
                   treeY + 56 - kFontHeight / 2, 0xffffffffu, false, 1);
            c.text(":(", treeX + kTreeW / 2 - textWidthOf(c, ":(") / 2,
                   treeY + kTreeH - kFontHeight, 0xffffffffu, false, 1);
        }
    }

    // 2. Window frame.
    blitGui(c, kWindowTexture, winX, winY, kWindowW, kWindowH, 0, 0);

    // 3. Tabs (only when more than one, like Java).
    if (tabs_.size() > 1) {
        for (int i = 0; i < static_cast<int>(tabs_.size()); ++i) {
            const Tab& tab = tabs_[i];
            const TabTypeMetrics& m = kTabTypes[tab.type];
            int iu = m.u + (tab.indexInType > 0 ? m.w : 0) +
                     (tab.indexInType == m.count - 1 ? m.w : 0);
            const int iv = m.v + (i == selectedTab_ ? m.h : 0);
            int ox = 0, oy = 0;
            switch (tab.type) {
            case 0: case 1: ox = (m.w + 4) * tab.indexInType; break;
            case 2: ox = -m.w + 4; break;
            case 3: ox = 248; break;
            }
            switch (tab.type) {
            case 0: oy = -m.h + 4; break;
            case 1: oy = 136; break;
            case 2: case 3: oy = m.h * tab.indexInType; break;
            }
            blitGui(c, kTabsTexture, winX + ox, winY + oy, m.w, m.h, iu, iv);
        }
        for (int i = 0; i < static_cast<int>(tabs_.size()); ++i) {
            const Tab& tab = tabs_[i];
            const TabTypeMetrics& m = kTabTypes[tab.type];
            int ox = 0, oy = 0, ix, iy;
            switch (tab.type) {
            case 0: case 1: ox = (m.w + 4) * tab.indexInType; break;
            case 2: ox = -m.w + 4; break;
            case 3: ox = 248; break;
            }
            switch (tab.type) {
            case 0: oy = -m.h + 4; break;
            case 1: oy = 136; break;
            case 2: case 3: oy = m.h * tab.indexInType; break;
            }
            ix = winX + ox; iy = winY + oy;
            switch (tab.type) {
            case 0: ix += 6; iy += 9; break;
            case 1: ix += 6; iy += 6; break;
            case 2: ix += 10; iy += 5; break;
            default: ix += 6; iy += 5; break;
            }
            if (tab.rootEntry)
                Screens::InGame::AbstractInventoryScreen::drawItemIcon(
                    c, tab.rootEntry->def.display.icon, ix, iy, 16);
        }
    }

    // 4. Title.
    if (c.text)
        c.text(translated("gui.advancements"), winX + 8, winY + 6,
               0x404040u, false, 1);

    // 5. Tab hover tooltips (Java drawWidgetTooltip second loop).
    if (tabs_.size() > 1) {
        for (const auto& tab : tabs_) {
            int ox = 0, oy = 0;
            const TabTypeMetrics& m = kTabTypes[tab.type];
            switch (tab.type) {
            case 0: case 1: ox = (m.w + 4) * tab.indexInType; break;
            case 2: ox = -m.w + 4; break;
            case 3: ox = 248; break;
            }
            switch (tab.type) {
            case 0: oy = -m.h + 4; break;
            case 1: oy = 136; break;
            case 2: case 3: oy = m.h * tab.indexInType; break;
            }
            const double x = winX + ox, y = winY + oy;
            if (vmx > x && vmx < x + m.w && vmy > y && vmy < y + m.h) {
                drawTabTooltip(c, tab, vmx, vmy);
                break;
            }
        }
    }

    Screen::render(context, mouseX, mouseY);
}

bool AdvancementsScreen::mouseClicked(double mouseX, double mouseY, int button) {
    const double vmx = mouseX / uiScale_;
    const double vmy = mouseY / uiScale_;
    if (button == 0) {
        const int t = tabAt(vmx, vmy);
        if (t >= 0) selectTab(t, true);
        // Java arms the drag latch on any button-0 drag, tab click or not.
        dragging_ = true;
        dragArmed_ = false;
        dragLastX_ = vmx;
        dragLastY_ = vmy;
    }
    return Screen::mouseClicked(mouseX, mouseY, button);
}

bool AdvancementsScreen::mouseMoved(double mouseX, double mouseY) {
    if (dragging_ && selectedTab_ >= 0 &&
        selectedTab_ < static_cast<int>(tabs_.size())) {
        const double vmx = mouseX / uiScale_;
        const double vmy = mouseY / uiScale_;
        if (!dragArmed_) {
            // Java field_2718: the first drag event only arms the latch.
            dragArmed_ = true;
        } else {
            scrollTab(tabs_[selectedTab_], vmx - dragLastX_, vmy - dragLastY_);
        }
        dragLastX_ = vmx;
        dragLastY_ = vmy;
        return true;
    }
    return Screen::mouseMoved(mouseX, mouseY);
}

bool AdvancementsScreen::mouseReleased(double mouseX, double mouseY, int button) {
    if (button == 0) dragging_ = false;
    return Screen::mouseReleased(mouseX, mouseY, button);
}

void AdvancementsScreen::removed() {
    // Java removed(): ClientPlayNetworkHandler.sendPacket(close()).
    if (onSelectTab_) onSelectTab_(false, {});
    Screen::removed();
}

bool AdvancementsScreen::keyPressed(int key) {
    // Java keyAdvancements (default L) toggles the screen closed too.
    if (key == GLFW_KEY_L || key == 256) { // L / ESC -> back
        if (backHandler_) backHandler_();
        return true;
    }
    return Screen::keyPressed(key);
}

} // namespace Client::Gui
