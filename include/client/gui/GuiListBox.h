#pragma once

#include "client/gui/Screen.h"

#include <functional>
#include <string>
#include <vector>

namespace Client::Gui {

// Java EntryListWidget/AlwaysSelectedEntryListWidget subset: a scrollable,
// single-selection text list drawn in virtual GUI coordinates. Screens own
// the virtual-space transform (see SingleplayerScreen::virtualContext) and
// forward mouse/scroll/key events here.
class GuiListBox {
public:
    struct Entry {
        std::string text;
        // "block:<namespaced>" renders the baked block model,
        // "item:<namespaced>" renders the item icon; empty = no icon.
        std::string icon;
        // Right-aligned label (e.g. the flat layer's "Top - 3" text).
        std::string suffix;
    };

    GuiListBox() = default;

    void setBounds(int x, int y, int width, int height, int rowHeight = 16);
    void setEntries(std::vector<Entry> entries);
    void setSelectedIndex(int index);
    int selectedIndex() const { return selected_; }
    int entryCount() const { return static_cast<int>(entries_.size()); }
    int scrollOffset() const { return scrollOffset_; }

    // context/mouse coords are in the same virtual space as the bounds.
    void render(const DrawContext& context, double mouseX, double mouseY,
                int textScale = 1) const;
    bool mouseClicked(double mouseX, double mouseY);
    // Scroll by virtual pixels (positive = down, like Java's scrollAmount).
    void scrollBy(double pixels);
    bool keyPressed(int key);   // GLFW up/down move the selection

private:
    int rowIndexAt(double mouseY) const;
    int maxScroll() const;

    int x_ = 0, y_ = 0, width_ = 0, height_ = 0, rowHeight_ = 16;
    int scrollOffset_ = 0;
    int selected_ = -1;
    std::vector<Entry> entries_;
};

} // namespace Client::Gui
