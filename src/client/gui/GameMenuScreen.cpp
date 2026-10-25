#include "client/gui/GameMenuScreen.h"

#include "util/text/TextPackage.h"

#include <algorithm>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

}

GameMenuScreen::GameMenuScreen(Action resume, Action options, Action returnToTitle)
    : Screen("menu.paused"), resume_(std::move(resume)), options_(std::move(options)),
      returnToTitle_(std::move(returnToTitle)) {}

void GameMenuScreen::initWidgets() {
    const int buttonWidth = std::min(320, std::max(220, width_ - 48));
    const int buttonHeight = 40;
    const int centerX = width_ / 2;
    const int startY = std::max(64, height_ / 4);
    auto addMenuButton = [&](int y, const std::string& label, Action action) {
        auto button = std::make_shared<ButtonWidget>(centerX - buttonWidth / 2, y,
                                                    buttonWidth, buttonHeight, label,
                                                    [action] { if (action) action(); });
        button->setTextScale(2);
        addButton(std::move(button));
    };

    addMenuButton(startY, translated("menu.returnToGame"), resume_);
    addMenuButton(startY + 52, translated("menu.options"), options_);
    addMenuButton(startY + 104, translated("menu.returnToMenu"), returnToTitle_);
}

void GameMenuScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.fill) context.fill(0, 0, width_, height_, 0x99000000u);
    if (context.text) {
        context.text(translated("menu.paused"), width_ / 2, std::max(24, height_ / 4 - 32),
                     0xffffffffu, true, 3);
    }
    Screen::render(context, mouseX, mouseY);
}

bool GameMenuScreen::keyPressed(int key) {
    if (key == 256) {
        if (resume_) resume_();
        return true;
    }
    return Screen::keyPressed(key);
}

}