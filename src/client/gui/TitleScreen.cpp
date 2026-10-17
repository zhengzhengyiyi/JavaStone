#include "client/gui/TitleScreen.h"
#include "util/text/TextPackage.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

int scaleAroundCenter(int position, int center) {
    return center + 2 * (position - center);
}

int scaleForegroundPosition(int position, int center) {
    return center + (3 * (position - center)) / 2;
}

int scaleForegroundSize(int size) {
    return (3 * size + 1) / 2;
}

}

TitleScreen::TitleScreen(ActionHandler actionHandler)
    : Screen("JavaStone"), actionHandler_(std::move(actionHandler)) {}

void TitleScreen::initWidgets() {
    const int center = width_ / 2;
    const int verticalCenter = height_ / 2;
    const int firstButtonY = height_ / 2 - 20;
    const int buttonWidth = scaleForegroundSize(400);
    const int buttonHeight = scaleForegroundSize(40);
    const int smallButtonWidth = scaleForegroundSize(196);
    const int singleplayerX = scaleForegroundPosition(scaleAroundCenter(center - 100, center), center);
    const int singleplayerY = scaleForegroundPosition(firstButtonY, verticalCenter);

    addButton(std::make_shared<ButtonWidget>(singleplayerX, singleplayerY,
        buttonWidth, buttonHeight, translated("menu.singleplayer"),
        [this] { activate(Action::Singleplayer); }));
    addButton(std::make_shared<ButtonWidget>(singleplayerX,
        scaleForegroundPosition(firstButtonY + 48, verticalCenter), buttonWidth, buttonHeight,
        translated("menu.multiplayer"),
        [this] { activate(Action::Multiplayer); }));
    addButton(std::make_shared<ButtonWidget>(
        scaleForegroundPosition(scaleAroundCenter(center - 100, center), center),
        scaleForegroundPosition(firstButtonY + 168, verticalCenter), smallButtonWidth, buttonHeight,
        translated("menu.options"),
        [this] { activate(Action::Options); }));
    addButton(std::make_shared<ButtonWidget>(
        scaleForegroundPosition(scaleAroundCenter(center + 2, center), center),
        scaleForegroundPosition(firstButtonY + 168, verticalCenter), smallButtonWidth, buttonHeight,
        translated("menu.quit"),
        [this] { activate(Action::Quit); }));
}

void TitleScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    if (context.panorama) context.panorama();
    else if (context.fill) context.fill(0, 0, width_, height_, 0xff18202au);

    if (context.image) {
        const int editionWidth = scaleForegroundSize(196);
        const int editionHeight = scaleForegroundSize(28);
        const int requestedLogoHalfWidth = scaleForegroundSize(310);
        const int requestedLogoHeight = scaleForegroundSize(88);
        const float logoFit = std::min({
            1.0f,
            static_cast<float>(std::max(width_ - 24, 0)) / (2.0f * requestedLogoHalfWidth),
            static_cast<float>(std::max(height_ - editionHeight - 32, 0)) / requestedLogoHeight
        });
        const int fittedLogoHalfWidth = static_cast<int>(std::lround(requestedLogoHalfWidth * logoFit));
        const int fittedLogoHeight = static_cast<int>(std::lround(requestedLogoHeight * logoFit));
        const int logoX = width_ / 2 - fittedLogoHalfWidth + 30;
        // const int logoY = std::max(12, (height_ - fittedLogoHeight - editionHeight) / 2);
        const int logoY = 150;
        const int editionY = std::min(height_ - editionHeight - 8,
                                       logoY + fittedLogoHeight - editionHeight / 3);
        context.image("minecraft/textures/gui/title/background/panorama_overlay.png",
                      0, 0, width_, height_, 0, 0, 16, 128, 16, 128, 0xffffffffu);
        context.image("minecraft/textures/gui/title/minecraft.png",
                      logoX, logoY,
                      fittedLogoHalfWidth, fittedLogoHeight,
                      0, 0, 155, 44, 256, 256, 0xffffffffu);
        context.image("minecraft/textures/gui/title/minecraft.png",
                      logoX + fittedLogoHalfWidth, logoY,
                      fittedLogoHalfWidth, fittedLogoHeight,
                      0, 45, 155, 44, 256, 256, 0xffffffffu);
        context.image("minecraft/textures/gui/title/edition.png",
                      width_ / 2 - editionWidth / 2, editionY,
                      editionWidth, editionHeight,
                      0, 0, 98, 14, 128, 16, 0xffffffffu);
    }
    if (context.text) {
        constexpr int footerScale = 3;
        context.text("JAVASTONE", width_ / 2, height_ - 10 - 8 * footerScale,
                     0xffffffffu, true, footerScale);
    }
    Screen::render(context, mouseX, mouseY);
}

bool TitleScreen::shouldCloseOnEscape() const { return false; }

std::optional<TitleScreen::Action> TitleScreen::getLastAction() const { return lastAction_; }

void TitleScreen::activate(Action action) {
    lastAction_ = action;
    if (actionHandler_) actionHandler_(action);
}

}