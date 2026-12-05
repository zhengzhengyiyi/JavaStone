#include "client/gui/screen/ingame/BookEditScreen.h"

#include "render/Window.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>

namespace Client::Gui::Screens::InGame {

namespace {
constexpr const char* kBookTexture = "minecraft/textures/gui/book.png";

std::string trim(const std::string& s) {
    std::size_t b = s.find_first_not_of(" \t");
    if (b == std::string::npos) return "";
    std::size_t e = s.find_last_not_of(" \t");
    return s.substr(b, e - b + 1);
}

// Java SharedConstants.isValidChar: printable, not DEL.
bool isValidChar(char c) {
    const auto b = static_cast<unsigned char>(c);
    return b >= 32 && b != 127;
}

// Java stripFromatting: drop section-sign lead/trail bytes and DEL.
std::string stripFormatting(std::string s) {
    s.erase(std::remove_if(s.begin(), s.end(), [](char c) {
                return c == '\xC2' || c == '\xA7' || c == '\x7F';
            }), s.end());
    return s;
}

bool utf8Cont(const std::string& s, int i) {
    return i >= 0 && i < static_cast<int>(s.size()) &&
           (static_cast<unsigned char>(s[i]) & 0xC0) == 0x80;
}
// Cursor index -> start of the UTF-8 char ending at/before i.
int prevCharBoundary(const std::string& s, int i) {
    int start = i - 1;
    while (start > 0 && utf8Cont(s, start)) --start;
    return std::max(start, 0);
}
int nextCharBoundary(const std::string& s, int i) {
    int end = i + 1;
    while (end < static_cast<int>(s.size()) && utf8Cont(s, end)) ++end;
    return end;
}
// Java Screen.findWordEdge approximations for Ctrl+Left/Right.
int wordLeftIndex(const std::string& s, int i) {
    i = prevCharBoundary(s, i);
    while (i > 0 && (s[i] == ' ' || s[i] == '\n')) i = prevCharBoundary(s, i);
    while (i > 0 && s[i] != ' ' && s[i] != '\n') i = prevCharBoundary(s, i);
    return i;
}
int wordRightIndex(const std::string& s, int i) {
    i = nextCharBoundary(s, i);
    const int n = static_cast<int>(s.size());
    while (i < n && (s[i] == ' ' || s[i] == '\n')) i = nextCharBoundary(s, i);
    while (i < n && s[i] != ' ' && s[i] != '\n') i = nextCharBoundary(s, i);
    return i;
}
} // namespace

BookEditScreen::BookEditScreen(
    std::string title, inventory::ItemStack book, int hand,
    std::string playerName, BookUpdateAction onBookUpdate,
    std::function<void()> onClose)
    : Client::Gui::Screen(std::move(title)),
      book_(std::move(book)),
      hand_(hand),
      onBookUpdate_(std::move(onBookUpdate)),
      onClose_(std::move(onClose)),
      playerName_(std::move(playerName)) {
    // Java: pages come from the item's "pages" tag; empty book gets one
    // blank page.
    pages_ = book_.bookPages;
    if (pages_.empty()) pages_.push_back("");
}

void BookEditScreen::init(int width, int height) {
    Client::Gui::Screen::init(width, height);

    // Java auto guiScale: largest integer keeping a >=320x240 GUI area,
    // capped at 4 — keeps the 192px book proportional on any window.
    scale_ = std::max(2, std::min(4,
        std::min(width / 320, height / 240)));

    const int bookX = (width_ - kBookW * scale_) / 2;
    const int bookY = 2 * scale_;

    // Page turn arrows — Java PageTurnWidget (23x13 book.png glyphs) at
    // i+43 / i+116, y=159.
    prevButton_ = std::make_shared<PageTurnWidget>(
        bookX + 43 * scale_, bookY + 157 * scale_, 23 * scale_, 13 * scale_,
        false, [this] { openPreviousPage(); });
    addWidget(prevButton_);
    nextButton_ = std::make_shared<PageTurnWidget>(
        bookX + 116 * scale_, bookY + 157 * scale_, 23 * scale_, 13 * scale_,
        true, [this] { openNextPage(); });
    addWidget(nextButton_);

    // Bottom buttons (Java y=196, w=98 h=20, gap 4).
    signButton_ = addButton(std::make_shared<ButtonWidget>(
        width_ / 2 - 102 * scale_, 196 * scale_, 100 * scale_,
        20 * scale_, "Sign", [this] {
            signing_ = true;
            updateButtons();
        }));
    doneButton_ = addButton(std::make_shared<ButtonWidget>(
        width_ / 2 + 2 * scale_, 196 * scale_, 100 * scale_,
        20 * scale_, "Done", [this] {
            finalizeBook(false);
            if (onClose_) onClose_();
        }));
    finalizeButton_ = addButton(std::make_shared<ButtonWidget>(
        width_ / 2 - 102 * scale_, 196 * scale_, 100 * scale_,
        20 * scale_, "Sign and Close", [this] {
            finalizeBook(true);
            if (onClose_) onClose_();
        }));
    cancelButton_ = addButton(std::make_shared<ButtonWidget>(
        width_ / 2 + 2 * scale_, 196 * scale_, 100 * scale_,
        20 * scale_, "Cancel", [this] {
            signing_ = false;
            updateButtons();
        }));
    updateButtons();
}

void BookEditScreen::tick() {
    ++tickCounter_;
}

void BookEditScreen::updateButtons() {
    if (prevButton_) prevButton_->setVisible(!signing_ && currentPage_ > 0);
    if (nextButton_) nextButton_->setVisible(!signing_);
    if (signButton_) signButton_->setVisible(!signing_);
    if (doneButton_) doneButton_->setVisible(!signing_);
    if (finalizeButton_) {
        finalizeButton_->setVisible(signing_);
        finalizeButton_->setActive(!trim(title_).empty());
    }
    if (cancelButton_) cancelButton_->setVisible(signing_);
}

void BookEditScreen::openPreviousPage() {
    if (currentPage_ > 0) --currentPage_;
    cursorIndex_ = highlightTo_ = 0;
    updateButtons();
}

void BookEditScreen::openNextPage() {
    if (currentPage_ < countPages() - 1) {
        ++currentPage_;
    } else {
        appendNewPage();
        if (currentPage_ < countPages() - 1) ++currentPage_;
    }
    cursorIndex_ = highlightTo_ = 0;
    updateButtons();
}

void BookEditScreen::appendNewPage() {
    if (countPages() >= kMaxPages) return;
    pages_.push_back("");
    dirty_ = true;
}

const std::string& BookEditScreen::getCurrentPageContent() const {
    static const std::string empty;
    if (currentPage_ >= 0 && currentPage_ < countPages())
        return pages_[currentPage_];
    return empty;
}

void BookEditScreen::setPageContent(const std::string& content) {
    if (currentPage_ >= 0 && currentPage_ < countPages()) {
        pages_[currentPage_] = content;
        dirty_ = true;
    }
}

void BookEditScreen::removeEmptyPages() {
    // Java: listIterator from the end — only trailing empty pages drop.
    while (!pages_.empty() && pages_.back().empty()) pages_.pop_back();
    if (!pages_.empty())
        currentPage_ = std::min(currentPage_, countPages() - 1);
}

void BookEditScreen::finalizeBook(bool signBook) {
    if (!dirty_) return;
    removeEmptyPages();

    inventory::ItemStack out = book_;
    out.bookPages = pages_;
    if (signBook) {
        out.bookTitle = trim(title_);
        out.bookAuthor = ""; // server fills in the real author
    }
    if (onBookUpdate_) onBookUpdate_(out, signBook, hand_);
}

// ---------------------------------------------------------------------------
// Text layout — Java wraps the 114px column with TextRenderer; we measure
// through the renderer's textWidth captured during render().
// ---------------------------------------------------------------------------

int BookEditScreen::measureText(const std::string& text) const {
    if (measure_) return measure_(text, scale_);
    return static_cast<int>(text.size()) * 8 * scale_;
}

std::vector<BookEditScreen::EditLine>
BookEditScreen::wrapText(const std::string& text, int maxWidthPx) const {
    std::vector<EditLine> lines;
    if (text.empty()) {
        lines.emplace_back();
        return lines;
    }
    const int maxWidth = std::max(1, maxWidthPx);
    std::size_t pos = 0;
    while (pos < text.size()) {
        EditLine line;
        line.start = pos;
        int width = 0;
        std::size_t lastSpace = std::string::npos;
        std::size_t i = pos;
        for (; i < text.size(); ++i) {
            const char c = text[i];
            if (c == '\n') break;
            const int cw = measureText(std::string(1, c));
            if (width + cw > maxWidth && i > pos) {
                if (lastSpace != std::string::npos && lastSpace > pos) {
                    line.end = lastSpace;
                    pos = lastSpace + 1;
                } else {
                    line.end = i;
                    pos = i;
                }
                break;
            }
            width += cw;
            line.prefix.push_back(width);
            if (c == ' ') lastSpace = i;
        }
        if (i >= text.size() || text[i] == '\n') {
            line.end = i;
            pos = (i < text.size() && text[i] == '\n') ? i + 1 : i;
        }
        // prefix was pushed for every scanned char; keep only this line's.
        line.prefix.resize(line.end - line.start);
        lines.push_back(std::move(line));
    }
    if (lines.empty()) lines.emplace_back();
    return lines;
}

const std::vector<BookEditScreen::EditLine>& BookEditScreen::editLines() const {
    const std::string& content = getCurrentPageContent();
    if (editCacheContent_ != content || editCachePage_ != currentPage_) {
        editCacheContent_ = content;
        editCachePage_ = currentPage_;
        editCacheLines_ = wrapText(content, columnWidthPx());
    }
    return editCacheLines_;
}

int BookEditScreen::lineIndexForOffset(std::size_t offset) const {
    const auto& lines = editLines();
    for (std::size_t i = 0; i < lines.size(); ++i) {
        if (offset <= lines[i].end || i + 1 == lines.size())
            return static_cast<int>(i);
    }
    return static_cast<int>(lines.size()) - 1;
}

void BookEditScreen::cursorScreenPos(int& x, int& y, int& lineIndex) const {
    const auto& lines = editLines();
    const int bookX = (width_ - kBookW * scale_) / 2;
    const int bookY = 2 * scale_;
    lineIndex = lineIndexForOffset(static_cast<std::size_t>(cursorIndex_));
    if (lineIndex < 0) lineIndex = 0;
    if (lineIndex >= static_cast<int>(lines.size()))
        lineIndex = static_cast<int>(lines.size()) - 1;
    const EditLine& line = lines[static_cast<std::size_t>(lineIndex)];
    const std::size_t local = static_cast<std::size_t>(cursorIndex_) > line.start
        ? static_cast<std::size_t>(cursorIndex_) - line.start : 0;
    const int px = local < line.prefix.size()
        ? line.prefix[local]
        : (line.prefix.empty() ? 0 : line.prefix.back());
    x = bookX + 36 * scale_ + px;
    y = bookY + (32 + lineIndex * kLineHeight) * scale_;
}

// ---------------------------------------------------------------------------
// Editing operations (Java keyPressedEditMode handlers).
// ---------------------------------------------------------------------------

void BookEditScreen::cursorLeft() {
    const std::string& s = getCurrentPageContent();
    if (cursorIndex_ > 0) {
        cursorIndex_ = Render::Window::isControlDown()
            ? wordLeftIndex(s, cursorIndex_)
            : prevCharBoundary(s, cursorIndex_);
    }
    if (!Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_SHIFT))
        collapseSelection();
}

void BookEditScreen::cursorRight() {
    const std::string& s = getCurrentPageContent();
    if (cursorIndex_ < static_cast<int>(s.size())) {
        cursorIndex_ = Render::Window::isControlDown()
            ? wordRightIndex(s, cursorIndex_)
            : nextCharBoundary(s, cursorIndex_);
    }
    if (!Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_SHIFT))
        collapseSelection();
}

void BookEditScreen::cursorWordLeft() {
    const std::string& s = getCurrentPageContent();
    if (cursorIndex_ > 0) cursorIndex_ = wordLeftIndex(s, cursorIndex_);
    if (!Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_SHIFT))
        collapseSelection();
}

void BookEditScreen::cursorWordRight() {
    const std::string& s = getCurrentPageContent();
    if (cursorIndex_ < static_cast<int>(s.size()))
        cursorIndex_ = wordRightIndex(s, cursorIndex_);
    if (!Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_SHIFT))
        collapseSelection();
}

void BookEditScreen::cursorUp() {
    const auto& lines = editLines();
    if (lines.empty()) return;
    int cx, cy, li;
    cursorScreenPos(cx, cy, li);
    const int colX = (width_ - kBookW * scale_) / 2 + 36 * scale_;
    const int relX = cx - colX;
    if (li == 0) {
        cursorIndex_ = 0;
    } else {
        const EditLine& target = lines[static_cast<std::size_t>(li - 1)];
        int best = 0;
        for (std::size_t i = 0; i < target.prefix.size(); ++i) {
            if (target.prefix[i] <= relX) best = static_cast<int>(i);
            else break;
        }
        cursorIndex_ = static_cast<int>(target.start + best);
    }
    if (!Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_SHIFT))
        collapseSelection();
}

void BookEditScreen::cursorDown() {
    const auto& lines = editLines();
    if (lines.empty()) return;
    int cx, cy, li;
    cursorScreenPos(cx, cy, li);
    const int colX = (width_ - kBookW * scale_) / 2 + 36 * scale_;
    const int relX = cx - colX;
    if (li >= static_cast<int>(lines.size()) - 1) {
        cursorIndex_ = static_cast<int>(getCurrentPageContent().size());
    } else {
        const EditLine& target = lines[static_cast<std::size_t>(li + 1)];
        int best = 0;
        for (std::size_t i = 0; i < target.prefix.size(); ++i) {
            if (target.prefix[i] <= relX) best = static_cast<int>(i);
            else break;
        }
        cursorIndex_ = static_cast<int>(target.start + best);
    }
    if (!Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_SHIFT))
        collapseSelection();
}

void BookEditScreen::cursorLineStart() {
    const auto& lines = editLines();
    const int li = lineIndexForOffset(static_cast<std::size_t>(cursorIndex_));
    if (li >= 0 && li < static_cast<int>(lines.size()))
        cursorIndex_ = static_cast<int>(lines[static_cast<std::size_t>(li)].start);
    if (!Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_SHIFT))
        collapseSelection();
}

void BookEditScreen::cursorLineEnd() {
    const auto& lines = editLines();
    const int li = lineIndexForOffset(static_cast<std::size_t>(cursorIndex_));
    if (li >= 0 && li < static_cast<int>(lines.size()))
        cursorIndex_ = static_cast<int>(lines[static_cast<std::size_t>(li)].end);
    if (!Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_SHIFT))
        collapseSelection();
}

std::string BookEditScreen::getHighlightedText() const {
    const std::string& s = getCurrentPageContent();
    const int lo = std::min(cursorIndex_, highlightTo_);
    const int hi = std::max(cursorIndex_, highlightTo_);
    return s.substr(static_cast<std::size_t>(lo),
                    static_cast<std::size_t>(hi - lo));
}

void BookEditScreen::removeHighlightedText() {
    if (!hasSelection()) return;
    const std::string& s = getCurrentPageContent();
    const int lo = std::min(cursorIndex_, highlightTo_);
    const int hi = std::max(cursorIndex_, highlightTo_);
    const std::string next = s.substr(0, static_cast<std::size_t>(lo)) +
                              s.substr(static_cast<std::size_t>(hi));
    cursorIndex_ = highlightTo_ = lo;
    setPageContent(next);
}

void BookEditScreen::writeString(const std::string& text) {
    if (hasSelection()) removeHighlightedText();
    const std::string content = getCurrentPageContent();
    cursorIndex_ = std::clamp(cursorIndex_, 0, static_cast<int>(content.size()));
    const std::string candidate =
        content.substr(0, static_cast<std::size_t>(cursorIndex_)) + text +
        content.substr(static_cast<std::size_t>(cursorIndex_));
    // Java writeString: wrapped height <= 128px and length < 1024.
    if (candidate.size() >= 1024) return;
    if (wrapText(candidate, columnWidthPx()).size() >
        static_cast<std::size_t>(kMaxLines))
        return;
    setPageContent(candidate);
    cursorIndex_ = highlightTo_ = std::min<int>(
        static_cast<int>(getCurrentPageContent().size()),
        cursorIndex_ + static_cast<int>(text.size()));
}

// ---------------------------------------------------------------------------
// Input.
// ---------------------------------------------------------------------------

bool BookEditScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (Screen::mouseClicked(mouseX, mouseY, button)) return true;
    if (button != 0 || signing_) return false;

    const int bookX = (width_ - kBookW * scale_) / 2;
    const int bookY = 2 * scale_;
    const int colX = bookX + 36 * scale_;
    const int colW = 114 * scale_;
    // Text area: the book's 114px column, up to kMaxLines rows.
    if (mouseX < colX || mouseX >= colX + colW ||
        mouseY < bookY + 32 * scale_ ||
        mouseY >= bookY + (32 + kMaxLines * kLineHeight) * scale_)
        return false;

    const auto& lines = editLines();
    const int relY = static_cast<int>(mouseY) - (bookY + 32 * scale_);
    const int li = std::clamp(relY / (kLineHeight * scale_), 0,
                              static_cast<int>(lines.size()) - 1);
    const EditLine& line = lines[static_cast<std::size_t>(li)];
    const int relX = static_cast<int>(mouseX) - colX;
    int best = 0;
    for (std::size_t i = 0; i < line.prefix.size(); ++i) {
        if (line.prefix[i] <= relX) best = static_cast<int>(i);
        else break;
    }
    cursorIndex_ = highlightTo_ = static_cast<int>(line.start + best);
    return true;
}

bool BookEditScreen::keyPressed(int key) {
    if (key == GLFW_KEY_ESCAPE) {
        // Java: closing the edit screen discards unsent edits.
        if (onClose_) onClose_();
        return true;
    }
    if (signing_) {
        // Java keyPressedSignMode.
        if (key == GLFW_KEY_BACKSPACE) {
            if (!title_.empty()) {
                title_.pop_back();
                updateButtons();
            }
            return true;
        }
        if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) {
            if (!title_.empty()) {
                finalizeBook(true);
                if (onClose_) onClose_();
            }
            return true;
        }
        return false;
    }

    // Java keyPressedEditMode.
    if (Render::Window::isControlDown()) {
        if (key == GLFW_KEY_A) { // select all
            highlightTo_ = 0;
            cursorIndex_ = static_cast<int>(getCurrentPageContent().size());
            return true;
        }
        if (key == GLFW_KEY_C) {
            Render::Window::setClipboardText(getHighlightedText());
            return true;
        }
        if (key == GLFW_KEY_X) {
            Render::Window::setClipboardText(getHighlightedText());
            removeHighlightedText();
            return true;
        }
        if (key == GLFW_KEY_V) {
            std::string pasted = Render::Window::getClipboardText();
            pasted.erase(std::remove(pasted.begin(), pasted.end(), '\r'),
                         pasted.end());
            pasted = stripFormatting(pasted);
            if (!pasted.empty()) {
                writeString(pasted);
                collapseSelection();
            }
            return true;
        }
    }

    switch (key) {
        case GLFW_KEY_BACKSPACE: {
            const std::string& content = getCurrentPageContent();
            if (!content.empty()) {
                if (hasSelection()) {
                    removeHighlightedText();
                } else if (cursorIndex_ > 0) {
                    const int start = prevCharBoundary(content, cursorIndex_);
                    const std::string next =
                        content.substr(0, static_cast<std::size_t>(start)) +
                        content.substr(static_cast<std::size_t>(cursorIndex_));
                    setPageContent(next);
                    cursorIndex_ = highlightTo_ = start;
                }
            }
            return true;
        }
        case GLFW_KEY_DELETE: {
            const std::string& content = getCurrentPageContent();
            if (!content.empty()) {
                if (hasSelection()) {
                    removeHighlightedText();
                } else if (cursorIndex_ < static_cast<int>(content.size())) {
                    const int end = nextCharBoundary(content, cursorIndex_);
                    const std::string next =
                        content.substr(0, static_cast<std::size_t>(cursorIndex_)) +
                        content.substr(static_cast<std::size_t>(end));
                    setPageContent(next);
                }
            }
            return true;
        }
        case GLFW_KEY_ENTER:
        case GLFW_KEY_KP_ENTER:
            writeString("\n");
            return true;
        case GLFW_KEY_LEFT:
            cursorLeft();
            return true;
        case GLFW_KEY_RIGHT:
            cursorRight();
            return true;
        case GLFW_KEY_UP:
            cursorUp();
            return true;
        case GLFW_KEY_DOWN:
            cursorDown();
            return true;
        case GLFW_KEY_PAGE_UP:
            openPreviousPage();
            return true;
        case GLFW_KEY_PAGE_DOWN:
            openNextPage();
            return true;
        case GLFW_KEY_HOME:
            cursorLineStart();
            return true;
        case GLFW_KEY_END:
            cursorLineEnd();
            return true;
    }
    return Screen::keyPressed(key);
}

bool BookEditScreen::charTyped(char character) {
    if (signing_) {
        // Java: title capped at 16 chars.
        if (title_.size() < kMaxTitleLength && isValidChar(character)) {
            title_ += character;
            updateButtons();
            dirty_ = true;
            return true;
        }
        return false;
    }
    if (isValidChar(character)) {
        writeString(std::string(1, character));
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// Render.
// ---------------------------------------------------------------------------

void BookEditScreen::render(const DrawContext& context, double mouseX,
                            double mouseY) {
    if (context.textWidth) measure_ = context.textWidth;

    if (context.fill)
        context.fill(0, 0, width_, height_, 0xC0101010u);
    if (context.image) {
        context.image(kBookTexture,
                      (width_ - kBookW * scale_) / 2, 2 * scale_,
                      kBookW * scale_, kBookH * scale_,
                      0, 0, kBookW, kBookH, 256, 256, 0xffffffffu);
    }

    const int bookX = (width_ - kBookW * scale_) / 2;
    const int bookY = 2 * scale_;
    const int colCenterX = bookX + (36 + 57) * scale_; // 114px column center

    if (signing_) {
        // Java: "Enter Book Title:" / title+"_" / "by <author>" centered in
        // the 114px column; warning trimmed at y=82.
        if (context.text) {
            context.text("Enter Book Title:", colCenterX,
                         bookY + 34 * scale_, 0xff000000u, true, scale_);
            const bool blink = (tickCounter_ / 6) % 2 == 0;
            const std::string shown = title_ + (blink ? "_" : " ");
            context.text(shown, colCenterX, bookY + 50 * scale_,
                         0xff000000u, true, scale_);
            context.text("by " + playerName_, colCenterX,
                         bookY + 60 * scale_, 0xff555555u, true, scale_);
            if (context.clippedText) {
                context.clippedText(
                    "Note! When you sign the book, it will no longer be editable.",
                    bookX + 36 * scale_, bookY + 82 * scale_, 0xff000000u,
                    scale_, bookX + 36 * scale_, bookY + 32 * scale_,
                    114 * scale_, 128 * scale_);
            } else {
                context.text(
                    "Note! When you sign the book, it will no longer be editable.",
                    bookX + 36 * scale_, bookY + 82 * scale_, 0xff000000u,
                    false, scale_);
            }
        }
    } else if (context.text || context.fill) {
        const std::string& content = getCurrentPageContent();
        const auto& lines = editLines();
        const int colX = bookX + 36 * scale_;

        // Page indicator — Java: top-right of the book, y=18.
        char indicator[64];
        std::snprintf(indicator, sizeof(indicator), "Page %d of %d",
                      currentPage_ + 1, std::max(countPages(), 1));
        if (context.text) {
            const int iw = context.textWidth
                ? context.textWidth(indicator, scale_) : 0;
            context.text(indicator,
                         bookX + (kBookW - 44) * scale_ - iw,
                         bookY + 18 * scale_, 0xff000000u, false, scale_);
        }

        // Selection highlight (Java drawHighlight: blue OR_REVERSE rects).
        if (context.fill && hasSelection()) {
            const int lo = std::min(cursorIndex_, highlightTo_);
            const int hi = std::max(cursorIndex_, highlightTo_);
            for (std::size_t li = 0; li < lines.size(); ++li) {
                const EditLine& line = lines[li];
                const std::size_t s = std::max<std::size_t>(
                    static_cast<std::size_t>(lo), line.start);
                const std::size_t e = std::min<std::size_t>(
                    static_cast<std::size_t>(hi), line.end);
                if (s >= e) continue;
                const int x0 = colX + (s - line.start < line.prefix.size()
                                           ? line.prefix[s - line.start]
                                           : (line.prefix.empty() ? 0 : line.prefix.back()));
                const int x1 = colX + (e - line.start < line.prefix.size()
                                           ? line.prefix[e - line.start]
                                           : (line.prefix.empty() ? 0 : line.prefix.back()));
                const int y = bookY + (32 + static_cast<int>(li) * kLineHeight) * scale_;
                context.fill(x0, y, std::max(x1 - x0, scale_),
                             kLineHeight * scale_, 0x8046A0F0u);
            }
        }

        // Page text — black, wrapped into the 114px column.
        if (context.text) {
            const int linesToDraw = std::min<int>(
                kMaxLines, static_cast<int>(lines.size()));
            for (int i = 0; i < linesToDraw; ++i) {
                const EditLine& line = lines[static_cast<std::size_t>(i)];
                const std::string view =
                    content.substr(line.start, line.end - line.start);
                context.text(view, colX,
                             bookY + (32 + i * kLineHeight) * scale_,
                             0xff000000u, false, scale_);
            }
        }

        // Cursor — Java blinks every 6 ticks; bar before a char, "_" at end.
        if ((tickCounter_ / 6) % 2 == 0) {
            int cx, cy, li;
            cursorScreenPos(cx, cy, li);
            if (cursorIndex_ < static_cast<int>(content.size())) {
                if (context.fill)
                    context.fill(cx, cy - scale_, cx + scale_,
                                 cy + (kLineHeight + 1) * scale_,
                                 0xff000000u);
            } else if (context.text) {
                context.text("_", cx, cy, 0xff000000u, false, scale_);
            }
        }
    }

    Screen::render(context, mouseX, mouseY);
}

} // namespace Client::Gui::Screens::InGame
