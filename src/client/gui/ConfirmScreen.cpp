#include "client/gui/ConfirmScreen.h"
#include "util/text/TextPackage.h"

#include <algorithm>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

// Java ConfirmScreen.init(): yes at (width/2 - 155, height/6 + 96, 150, 20),
// no at (+160, same row).
constexpr int kButtonY = 96;
constexpr int kButtonWidth = 150;
constexpr int kButtonHeight = 20;
constexpr int kButtonGap = 160;

std::vector<std::string> splitWords(const std::string& text) {
    std::vector<std::string> words;
    std::string current;
    for (char c : text) {
        if (c == ' ' || c == '\n') {
            if (!current.empty()) {
                words.push_back(current);
                current.clear();
            }
        } else {
            current.push_back(c);
        }
    }
    if (!current.empty()) words.push_back(current);
    return words;
}

}

ConfirmScreen::ConfirmScreen(std::string title, std::string message,
                             std::string yesText, std::string noText, Callback callback)
    : Screen(std::move(title)), message_(std::move(message)),
      yesText_(std::move(yesText)), noText_(std::move(noText)), callback_(std::move(callback)) {
}

void ConfirmScreen::init(int width, int height) {
    Screen::init(width, height);

    auto respond = [this](bool result) {
        if (callback_) callback_(result);
    };
    addButton(std::make_shared<ButtonWidget>(
        width_ / 2 - 155, height_ / 6 + kButtonY, kButtonWidth, kButtonHeight,
        yesText_, [respond] { respond(true); }));
    addButton(std::make_shared<ButtonWidget>(
        width_ / 2 - 155 + kButtonGap, height_ / 6 + kButtonY, kButtonWidth, kButtonHeight,
        noText_, [respond] { respond(false); }));
}

void ConfirmScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) {
        context.fill(0, 0, width_, height_, 0xffc6c6c6u);
        context.fill(0, 0, width_, height_, 0x60050505u);
    }

    // Java wraps the message to width - 50 and centers each line. Wrapping
    // needs text metrics, which only exist inside render().
    if (messageLines_.empty() && context.textWidth) {
        const int maxWidth = std::max(1, width_ - 50);
        std::string current;
        for (const std::string& word : splitWords(message_)) {
            const std::string candidate = current.empty() ? word : current + " " + word;
            if (!current.empty() && context.textWidth(candidate, 1) > maxWidth) {
                messageLines_.push_back(current);
                current = word;
            } else {
                current = candidate;
            }
        }
        if (!current.empty()) messageLines_.push_back(current);
    }

    if (context.text) {
        context.text(getTitle(), width_ / 2, 70, 0xffffffffu, true, 1);
        int y = 90;
        for (const std::string& line : messageLines_) {
            context.text(line, width_ / 2, y, 0xffffffffu, true, 1);
            y += 9;
        }
    }

    Screen::render(context, mouseX, mouseY);
}

bool ConfirmScreen::keyPressed(int key) {
    // Java: ESC answers "no" (shouldCloseOnEsc is false).
    if (key == 256) {
        if (callback_) callback_(false);
        return true;
    }
    return Screen::keyPressed(key);
}

}
