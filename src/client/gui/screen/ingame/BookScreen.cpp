#include "client/gui/screen/ingame/BookScreen.h"

#include "util/text/TextPackage.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cstdio>

namespace Client::Gui::Screens::InGame {

namespace {
constexpr const char* kBookTexture = "minecraft/textures/gui/book.png";
} // namespace

BookScreen::BookScreen(inventory::ItemStack book, std::function<void()> onClose)
    : Client::Gui::Screen("Book"), book_(std::move(book)),
      onClose_(std::move(onClose)) {
    pages_ = book_.bookPages;
    if (pages_.empty()) pages_.push_back("");
}

void BookScreen::init(int width, int height) {
    Client::Gui::Screen::init(width, height);

    // Java auto guiScale (same rule as BookEditScreen).
    scale_ = std::max(2, std::min(4,
        std::min(width / 320, height / 240)));

    const int bookX = (width_ - kBookW * scale_) / 2;
    const int bookY = 2 * scale_;

    // Java PageTurnWidget positions (i+43 / i+116, y=159) — 23x13 arrow
    // glyphs drawn from book.png, not widgets.png buttons.
    prevButton_ = std::make_shared<PageTurnWidget>(
        bookX + 43 * scale_, bookY + 157 * scale_, 23 * scale_, 13 * scale_,
        false, [this] { goToPreviousPage(); });
    addWidget(prevButton_);
    nextButton_ = std::make_shared<PageTurnWidget>(
        bookX + 116 * scale_, bookY + 157 * scale_, 23 * scale_, 13 * scale_,
        true, [this] { goToNextPage(); });
    addWidget(nextButton_);

    // Java: Done at width/2-100, y=196, 200x20.
    doneButton_ = addButton(std::make_shared<ButtonWidget>(
        width_ / 2 - 100 * scale_, 196 * scale_, 200 * scale_,
        20 * scale_, "Done", [this] {
            if (onClose_) onClose_();
        }));
    updateButtons();
}

void BookScreen::updateButtons() {
    if (prevButton_) prevButton_->setVisible(pageIndex_ > 0);
    if (nextButton_) nextButton_->setVisible(pageIndex_ < pageCount() - 1);
}

void BookScreen::goToPreviousPage() {
    if (pageIndex_ > 0) --pageIndex_;
    updateButtons();
}

void BookScreen::goToNextPage() {
    if (pageIndex_ < pageCount() - 1) ++pageIndex_;
    updateButtons();
}

std::string BookScreen::pageDisplayText(const std::string& jsonOrPlain) {
    // Java WrittenBookContents.getLine: Text.Serializer.fromJson, falling
    // back to LiteralText(raw) on parse failure.
    if (!jsonOrPlain.empty() && jsonOrPlain.front() == '{') {
        try {
            if (auto text = Texts::Text::Serializer::fromJson(jsonOrPlain))
                return text->asString();
        } catch (...) {
        }
    }
    return jsonOrPlain;
}

std::vector<std::string> BookScreen::wrapPage(const std::string& text) const {
    // Java Texts.wrapLines(text, 114, font, true, true): word wrap to the
    // 114 GUI-px column, measured in screen pixels (114 * scale_).
    const int maxWidth = 114 * scale_;
    const auto measure = [&](const std::string& s) {
        if (measure_) return measure_(s, scale_);
        return static_cast<int>(s.size()) * 8 * scale_;
    };
    std::vector<std::string> lines;
    std::size_t pos = 0;
    while (pos < text.size() &&
           lines.size() < static_cast<std::size_t>(kMaxLines_)) {
        const std::size_t lineStart = pos;
        std::size_t end = pos;
        int width = 0;
        std::size_t lastSpace = std::string::npos;
        while (end < text.size() && text[end] != '\n') {
            const int cw = measure(std::string(1, text[end]));
            if (width + cw > maxWidth && end > lineStart) {
                if (lastSpace != std::string::npos && lastSpace > lineStart) {
                    end = lastSpace;
                    pos = lastSpace + 1;
                } else {
                    pos = end;
                }
                break;
            }
            width += cw;
            if (text[end] == ' ') lastSpace = end;
            ++end;
        }
        if (end >= text.size() || text[end] == '\n') {
            pos = (end < text.size() && text[end] == '\n') ? end + 1 : end;
        }
        std::string line = text.substr(lineStart, end - lineStart);
        while (!line.empty() && line.back() == ' ') line.pop_back();
        lines.push_back(line);
        if (pos >= text.size()) break;
    }
    return lines;
}

void BookScreen::render(const DrawContext& context, double mouseX,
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

    // Java wraps once per page (cachedPage); we cache by pageIndex_.
    const std::string pageText = pageDisplayText(
        pageIndex_ < static_cast<int>(pages_.size())
            ? pages_[pageIndex_] : std::string());
    if (cachedPageText_ != pageText || cachedPageIndex_ != pageIndex_ ||
        scale_ != cachedScale_) {
        cachedLines_ = wrapPage(pageText);
        cachedPageText_ = pageText;
        cachedPageIndex_ = pageIndex_;
        cachedScale_ = scale_;
    }

    if (context.text) {
        // "Page X of Y" top-right of the book (Java: i-k+192-44, y=18).
        char indicator[64];
        std::snprintf(indicator, sizeof(indicator), "Page %d of %d",
                      pageIndex_ + 1, std::max(pageCount(), 1));
        const int iw = context.textWidth
            ? context.textWidth(indicator, scale_) : 0;
        context.text(indicator,
                     bookX + (kBookW - 44) * scale_ - iw,
                     bookY + 18 * scale_, 0xff000000u, false, scale_);

        const int linesToDraw = std::min<int>(kMaxLines_,
                                              static_cast<int>(cachedLines_.size()));
        for (int i = 0; i < linesToDraw; ++i) {
            context.text(cachedLines_[i],
                         bookX + 36 * scale_,
                         bookY + (32 + i * kLineHeight_) * scale_,
                         0xff000000u, false, scale_);
        }
    }

    Screen::render(context, mouseX, mouseY);
}

bool BookScreen::keyPressed(int key) {
    // Java: left/right arrows turn pages before falling through to ESC.
    if (key == GLFW_KEY_LEFT) {
        goToPreviousPage();
        return true;
    }
    if (key == GLFW_KEY_RIGHT) {
        goToNextPage();
        return true;
    }
    if (key == GLFW_KEY_ESCAPE) {
        if (onClose_) onClose_();
        return true;
    }
    return Screen::keyPressed(key);
}

} // namespace Client::Gui::Screens::InGame
