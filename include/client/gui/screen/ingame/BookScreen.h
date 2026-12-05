#pragma once

#include "client/gui/Screen.h"
#include "inventory/ItemStack.h"

#include <functional>
#include <string>
#include <vector>

namespace Client::Gui::Screens::InGame {

/**
 * BookScreen — Java's read-only book reader
 * (net.minecraft.client.gui.screen.ingame.BookScreen): the 192x192
 * book.png page, page-turn arrows, arrow-key paging, and the
 * "Page X of Y" indicator. Pages come from a written_book's
 * bookPages (JSON text components rendered via Texts parser,
 * falling back to the raw string like Java's LiteralText path).
 */
class BookScreen final : public Client::Gui::Screen {
public:
    explicit BookScreen(inventory::ItemStack book,
                        std::function<void()> onClose = {});

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX,
                double mouseY) override;
    bool keyPressed(int key) override;
    bool shouldCloseOnEscape() const override { return true; }
    bool pausesGame() const override { return false; }

private:
    void updateButtons();
    void goToPreviousPage();
    void goToNextPage();
    int pageCount() const { return static_cast<int>(pages_.size()); }
    // Parses a page's JSON text component to display text (Java
    // WrittenBookContents.getLine -> Text.asFormattedString).
    static std::string pageDisplayText(const std::string& jsonOrPlain);
    // Word-wraps display text to the book's 114 GUI-px text column,
    // measured through the renderer's textWidth.
    std::vector<std::string> wrapPage(const std::string& text) const;

    inventory::ItemStack book_;
    std::function<void()> onClose_;
    std::vector<std::string> pages_;
    int pageIndex_ = 0;
    mutable std::vector<std::string> cachedLines_;
    mutable std::string cachedPageText_;
    mutable int cachedPageIndex_ = -1;
    mutable int cachedScale_ = -1;
    int scale_ = 3;
    std::function<int(const std::string&, int)> measure_;

    std::shared_ptr<PageTurnWidget> prevButton_;
    std::shared_ptr<PageTurnWidget> nextButton_;
    std::shared_ptr<ButtonWidget> doneButton_;

    static constexpr int kBookW = 192;
    static constexpr int kBookH = 192;
    // Java: min(128/fontHeight≈14, wrapped) lines of 9px each.
    static constexpr int kMaxLines_ = 14;
    static constexpr int kLineHeight_ = 9;
};

} // namespace Client::Gui::Screens::InGame
