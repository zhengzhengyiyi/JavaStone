#pragma once

#include "client/gui/Screen.h"
#include "inventory/ItemStack.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace Client::Gui::Screens::InGame {

/**
 * BookEditScreen — Java's writable-book editor
 * (net.minecraft.client.gui.screen.ingame.BookEditScreen): the 192x192
 * book.png page, custom text editing (cursor + selection, no text-field
 * widget — Java edits the page string directly), page turn arrows, and
 * the sign flow (title entry -> "Sign and Close" / "Cancel").
 *
 * Edits live in `pages_`/`title_`; finalizeBook sends a
 * BookUpdateC2SPacket through onBookUpdate and closes. ESC discards
 * edits without sending, like Java.
 */
class BookEditScreen final : public Client::Gui::Screen {
public:
    using BookUpdateAction = std::function<void(
        const inventory::ItemStack& book, bool signedBook, int hand)>;

    BookEditScreen(std::string title, inventory::ItemStack book, int hand,
                   std::string playerName, BookUpdateAction onBookUpdate,
                   std::function<void()> onClose);

    void init(int width, int height) override;
    void tick() override;
    void render(const DrawContext& context, double mouseX,
                double mouseY) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool keyPressed(int key) override;
    bool charTyped(char character) override;
    bool shouldCloseOnEscape() const override { return true; }
    bool pausesGame() const override { return false; }

private:
    void updateButtons();
    void finalizeBook(bool signBook);
    void appendNewPage();
    void openPreviousPage();
    void openNextPage();
    int countPages() const { return static_cast<int>(pages_.size()); }
    const std::string& getCurrentPageContent() const;
    void setPageContent(const std::string& content);
    void writeString(const std::string& text);
    void removeEmptyPages();
    std::string getHighlightedText() const;
    void removeHighlightedText();
    void collapseSelection() { highlightTo_ = cursorIndex_; }
    bool hasSelection() const { return highlightTo_ != cursorIndex_; }

    // Cursor movement (Java keyPressedEditMode ops).
    void cursorLeft();
    void cursorRight();
    void cursorWordLeft();
    void cursorWordRight();
    void cursorUp();
    void cursorDown();
    void cursorLineStart();
    void cursorLineEnd();

    // Wrapped-line layout. Java wraps the 114px column with the font;
    // we measure through the renderer's textWidth captured in render().
    struct EditLine {
        std::size_t start = 0;
        std::size_t end = 0;
        std::vector<int> prefix; // prefix[i] = x offset of char i; [len] = width
    };
    const std::vector<EditLine>& editLines() const;
    std::vector<EditLine> wrapText(const std::string& text,
                                   int maxWidthPx) const;
    // Pixel width of `text` at the current GUI scale; falls back to an
    // 8px-per-char estimate before the first render.
    int measureText(const std::string& text) const;
    int columnWidthPx() const { return 114 * scale_; }
    // Screen-space (x, y) of the cursor cell + its visual line index.
    void cursorScreenPos(int& x, int& y, int& lineIndex) const;
    int lineIndexForOffset(std::size_t offset) const;

    inventory::ItemStack book_;
    int hand_ = 0;
    BookUpdateAction onBookUpdate_;
    std::function<void()> onClose_;
    std::string playerName_;

    std::vector<std::string> pages_;
    std::string title_;
    int currentPage_ = 0;
    bool signing_ = false;
    bool dirty_ = false;

    // Java BookEditScreen editing state.
    int cursorIndex_ = 0;
    int highlightTo_ = 0;
    int tickCounter_ = 0;

    int scale_ = 3;
    std::function<int(const std::string&, int)> measure_;
    mutable std::string editCacheContent_;
    mutable int editCachePage_ = -1;
    mutable std::vector<EditLine> editCacheLines_;

    std::shared_ptr<PageTurnWidget> prevButton_;
    std::shared_ptr<PageTurnWidget> nextButton_;
    std::shared_ptr<ButtonWidget> signButton_;
    std::shared_ptr<ButtonWidget> doneButton_;
    std::shared_ptr<ButtonWidget> finalizeButton_;
    std::shared_ptr<ButtonWidget> cancelButton_;

    static constexpr int kBookW = 192;
    static constexpr int kBookH = 192;
    static constexpr int kMaxPages = 100;
    static constexpr std::size_t kMaxPageLength = 1024; // Java writeString cap
    static constexpr std::size_t kMaxTitleLength = 16;  // Java UI limit
    static constexpr int kLineHeight = 9;   // Java fontHeight
    static constexpr int kMaxLines = 14;    // 128px / 9px wrapped-height cap
};

} // namespace Client::Gui::Screens::InGame
