#include "client/gui/DeathScreen.h"

#include "util/text/TextPackage.h"

#include <algorithm>
#include <cmath>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

// Java's DeathScreen draws everything in GUI pixels (854x480 space). Scale
// those coordinates to the real framebuffer like SingleplayerScreen does.
float uiScale(int width, int height) {
    return std::min(width / 854.0f, height / 480.0f);
}

}

DeathScreen::DeathScreen(std::string message, bool isHardcore, Action onRespawn, Action onQuitToTitle)
    : Screen(isHardcore ? translated("deathScreen.title.hardcore") : translated("deathScreen.title")),
      message_(std::move(message)), isHardcore_(isHardcore),
      onRespawn_(std::move(onRespawn)), onQuitToTitle_(std::move(onQuitToTitle)) {}

void DeathScreen::initWidgets() {
    ticksSinceDeath_ = 0;

    std::string respawnLabel;
    std::string quitLabel;
    if (isHardcore_) {
        // Java: isInSingleplayer() is always true here.
        respawnLabel = translated("deathScreen.spectate");
        quitLabel = translated("deathScreen.deleteWorld");
    } else {
        respawnLabel = translated("deathScreen.respawn");
        quitLabel = translated("deathScreen.titleScreen");
    }

    const float s = uiScale(width_, height_);
    const float guiHeight = height_ / s;
    const int buttonWidth = static_cast<int>(200 * s);
    const int buttonHeight = static_cast<int>(20 * s);
    const int buttonX = width_ / 2 - buttonWidth / 2;
    const int buttonY1 = static_cast<int>((guiHeight / 4 + 72) * s);
    const int buttonY2 = static_cast<int>((guiHeight / 4 + 96) * s);

    auto respawnButton = std::make_shared<ButtonWidget>(
        buttonX, buttonY1, buttonWidth, buttonHeight, respawnLabel,
        [this] { if (onRespawn_) onRespawn_(); });
    auto quitButton = std::make_shared<ButtonWidget>(
        buttonX, buttonY2, buttonWidth, buttonHeight, quitLabel,
        [this] { if (onQuitToTitle_) onQuitToTitle_(); });
    const int textScale = std::max(1, static_cast<int>(std::lround(s)));
    respawnButton->setTextScale(textScale);
    quitButton->setTextScale(textScale);
    addButton(respawnButton);
    addButton(quitButton);

    // Java disables every button until ticksSinceDeath reaches 20.
    respawnButton->setActive(false);
    quitButton->setActive(false);
}

void DeathScreen::tick() {
    ++ticksSinceDeath_;
    if (ticksSinceDeath_ == 20) {
        for (const auto& child : children_) {
            child->setActive(true);
        }
    }
}

void DeathScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    // Java fillGradient(0, 0, w, h, 0x60500000, -1602211792), approximated
    // with horizontal bands since DrawContext only has solid fills.
    if (context.fill) {
        constexpr unsigned int topColor = 0x60500000u;
        const unsigned int bottomColor = static_cast<unsigned int>(-1602211792);
        constexpr int bands = 48;
        const int bandHeight = std::max(1, height_ / bands);
        for (int i = 0; i < bands; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(bands - 1);
            const auto lerp = [](unsigned int a, unsigned int b, float f) {
                const auto channel = [](unsigned int c, int shift) {
                    return static_cast<unsigned int>(((c >> shift) & 0xffu));
                };
                unsigned int result = 0;
                for (int shift = 24; shift >= 0; shift -= 8) {
                    const int va = static_cast<int>(channel(a, shift));
                    const int vb = static_cast<int>(channel(b, shift));
                    const unsigned int v = static_cast<unsigned int>(va + (vb - va) * f + 0.5f);
                    result |= v << shift;
                }
                return result;
            };
            const int y = i * bandHeight;
            const int h = (i == bands - 1) ? height_ - y : bandHeight;
            context.fill(0, y, width_, h, lerp(topColor, bottomColor, t));
        }
    }

    if (context.text) {
        const float s = uiScale(width_, height_);
        const int normalScale = std::max(1, static_cast<int>(std::lround(s)));
        const int titleScale = std::max(1, static_cast<int>(std::lround(2 * s)));

        // Java pushes a 2x matrix and draws the title at (width/2/2, 30),
        // i.e. centred, 16px font, top edge at GUI y=60.
        context.text(getTitle(), width_ / 2, static_cast<int>(60 * s), 0xffffffffu, true, titleScale);

        if (!message_.empty()) {
            context.text(message_, width_ / 2, static_cast<int>(85 * s), 0xffffffffu, true, normalScale);
        }

        // "Score: <yellow>0</yellow>" — there is no score system yet.
        const std::string prefix = translated("deathScreen.score") + ": ";
        const std::string value = "0";
        const int textWidth = (context.textWidth
            ? context.textWidth(prefix, normalScale) + context.textWidth(value, normalScale)
            : static_cast<int>((prefix.size() + value.size()) * 6 * normalScale));
        int cursorX = width_ / 2 - textWidth / 2;
        context.text(prefix, cursorX, static_cast<int>(100 * s), 0xffffffffu, false, normalScale);
        cursorX += context.textWidth ? context.textWidth(prefix, normalScale)
                                     : static_cast<int>(prefix.size() * 6 * normalScale);
        context.text(value, cursorX, static_cast<int>(100 * s), 0xffff55u, false, normalScale);
    }

    Screen::render(context, mouseX, mouseY);
}

}
