#include "client/gui/GuiListBox.h"

#include "inventory/ItemRegistry.h"

#include <algorithm>
#include <cmath>

namespace Client::Gui {

void GuiListBox::setBounds(int x, int y, int w, int h, int rowHeight) {
    x_ = x; y_ = y; width_ = w; height_ = h;
    rowHeight_ = std::max(8, rowHeight);
    scrollOffset_ = std::clamp(scrollOffset_, 0, maxScroll());
}

void GuiListBox::setEntries(std::vector<Entry> entries) {
    entries_ = std::move(entries);
    selected_ = entries_.empty() ? -1 : std::clamp(selected_, -1,
        static_cast<int>(entries_.size()) - 1);
    scrollOffset_ = std::clamp(scrollOffset_, 0, maxScroll());
}

void GuiListBox::setSelectedIndex(int index) {
    selected_ = entries_.empty() ? -1
        : std::clamp(index, 0, static_cast<int>(entries_.size()) - 1);
}

int GuiListBox::rowIndexAt(double mouseY) const {
    const int relative = static_cast<int>(mouseY - y_) + scrollOffset_;
    if (relative < 0) return -1;
    const int index = relative / rowHeight_;
    return index < static_cast<int>(entries_.size()) ? index : -1;
}

int GuiListBox::maxScroll() const {
    return std::max(0, static_cast<int>(entries_.size()) * rowHeight_ - height_);
}

void GuiListBox::scrollBy(double pixels) {
    scrollOffset_ = std::clamp(scrollOffset_ + static_cast<int>(pixels),
                               0, maxScroll());
}

bool GuiListBox::mouseClicked(double mouseX, double mouseY) {
    if (mouseX < x_ || mouseX >= x_ + width_ ||
        mouseY < y_ || mouseY >= y_ + height_) return false;
    const int index = rowIndexAt(mouseY);
    if (index < 0) return true;   // clicked inside the list but not a row
    setSelectedIndex(index);
    return true;
}

bool GuiListBox::keyPressed(int key) {
    if (entries_.empty()) return false;
    if (key == 265) {   // GLFW_KEY_UP
        setSelectedIndex(selected_ < 0 ? static_cast<int>(entries_.size()) - 1
                                       : selected_ - 1);
        return true;
    }
    if (key == 264) {   // GLFW_KEY_DOWN
        setSelectedIndex(selected_ < 0 ? 0 : selected_ + 1);
        return true;
    }
    return false;
}

void GuiListBox::render(const DrawContext& context, double mouseX,
                        double mouseY, int textScale) const {
    if (!context.fill && !context.text) return;
    const int firstRow = scrollOffset_ / rowHeight_;
    const int lastRow = std::min(static_cast<int>(entries_.size()),
        (scrollOffset_ + height_) / rowHeight_ + 1);
    for (int index = firstRow; index < lastRow; ++index) {
        const int rowY = y_ + index * rowHeight_ - scrollOffset_;
        if (rowY + rowHeight_ < y_ || rowY > y_ + height_) continue;
        const bool selected = index == selected_;
        const bool hovered = mouseX >= x_ && mouseX < x_ + width_ &&
                             mouseY >= rowY && mouseY < rowY + rowHeight_;
        if (context.fill) {
            // Java EntryListWidget: selected = 0x80FFFFFF-ish highlight,
            // hovered = fainter.
            const unsigned int highlight = selected ? 0x80ffffffu
                : hovered ? 0x40ffffffu : 0u;
            if (highlight) context.fill(x_, rowY, width_, rowHeight_, highlight);
        }
        const Entry& entry = entries_[index];
        int textX = x_ + 6;
        const int textY = rowY + (rowHeight_ - 8 * std::max(1, textScale)) / 2;
        if (!entry.icon.empty()) {
            if (entry.icon.rfind("block:", 0) == 0 && context.blockModel) {
                context.blockModel(entry.icon.substr(6), x_ + 2, rowY + 1, 14);
            } else if (entry.icon.rfind("item:", 0) == 0 && context.builtinItem) {
                const auto* def = inventory::ItemRegistry::byIdentifier(
                    entry.icon.substr(5));
                if (def) context.builtinItem(def->id, x_ + 2, rowY + 1, 14);
            }
            textX = x_ + 22;
        }
        if (context.text && !entry.text.empty()) {
            context.text(entry.text, textX, textY, 0xffffffffu, false,
                         std::max(1, textScale));
        }
        if (context.text && !entry.suffix.empty()) {
            const int suffixWidth = context.textWidth
                ? context.textWidth(entry.suffix, std::max(1, textScale)) : 0;
            context.text(entry.suffix, x_ + width_ - 4 - suffixWidth, textY,
                         0xffffffffu, false, std::max(1, textScale));
        }
    }
    // Scrollbar (Java always draws one when scrollable).
    if (context.fill && maxScroll() > 0) {
        const int barX = x_ + width_ - 6;
        const int barHeight = std::max(8, height_ * height_ / maxScroll());
        const int barY = y_ + (height_ - barHeight) * scrollOffset_ / maxScroll();
        context.fill(barX, y_, 4, height_, 0x80404040u);
        context.fill(barX, barY, 4, barHeight, 0xc0c0c0c0u);
    }
}

} // namespace Client::Gui
