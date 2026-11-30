#include "client/gui/GameMenuScreen.h"

#include "util/text/TextPackage.h"

#include <algorithm>
#include <cmath>

namespace Client::Gui {
namespace {

std::string translated(const std::string& key) {
    return Texts::TranslatableText(key).getString();
}

}

GameMenuScreen::GameMenuScreen(Action resume, Action options, Action returnToTitle,
                               Action advancements, Action stats,
                               Action feedback, Action reportBugs,
                               Action shareToLan, std::string quitLabel,
                               int guiScale, bool pauseGame)
    : Screen("menu.game"), resume_(std::move(resume)), options_(std::move(options)),
      returnToTitle_(std::move(returnToTitle)), advancements_(std::move(advancements)),
      stats_(std::move(stats)), feedback_(std::move(feedback)),
      reportBugs_(std::move(reportBugs)), shareToLan_(std::move(shareToLan)),
      quitLabel_(std::move(quitLabel)), guiScale_(guiScale), pauseGame_(pauseGame) {}

void GameMenuScreen::init(int width, int height) {
    // Java ScaledResolution: explicit guiScale when set, otherwise the largest
    // integer scale that keeps at least 320x240 GUI pixels. The pause menu is
    // intentionally one step smaller than Java's automatic scale.
    const int javaScale = std::max(1, std::min(width / 320, height / 240));
    const int autoScale = std::max(1, (javaScale * 3) / 4);
    const int scale = std::max(1, guiScale_ > 0 ? guiScale_ : autoScale);
    uiScale_ = static_cast<float>(scale);
    uiWidth_ = width / scale;
    uiHeight_ = height / scale;
    Screen::init(width, height);
}

DrawContext GameMenuScreen::virtualContext(const DrawContext& context) const {
    DrawContext scaled = context;
    const float s = uiScale_;
    const int ts = uiTextScale();
    const auto X = [s](int v) { return static_cast<int>(std::lround(v * s)); };
    if (context.fill) {
        scaled.fill = [context, X](int x, int y, int w, int h, unsigned int color) {
            context.fill(X(x), X(y), X(w), X(h), color);
        };
    }
    if (context.image) {
        scaled.image = [context, X](const std::string& asset, int x, int y, int w, int h,
                                    int u, int v, int sw, int sh, int tw, int th,
                                    unsigned int tint) {
            context.image(asset, X(x), X(y), X(w), X(h), u, v, sw, sh, tw, th, tint);
        };
    }
    if (context.text) {
        scaled.text = [context, X, ts](const std::string& text, int x, int y,
                                       unsigned int color, bool centered, int scale) {
            context.text(text, X(x), X(y), color, centered, scale * ts);
        };
    }
    if (context.textWidth) {
        scaled.textWidth = [context, s, ts](const std::string& text, int scale) {
            return context.textWidth
                ? static_cast<int>(std::lround(context.textWidth(text, scale * ts) / s))
                : 0;
        };
    }
    return scaled;
}

void GameMenuScreen::initWidgets() {
    const auto S = [this](double v) { return static_cast<int>(std::lround(v * uiScale_)); };
    const int textScale = uiTextScale();
    const double left = uiWidth_ / 2.0 - 102.0;
    const double center = uiWidth_ / 2.0 + 4.0;
    const double top = uiHeight_ / 4.0 - 16.0;
    auto addMenuButton = [&](double x, double y, double w, double h,
                             const std::string& label, Action action) {
        auto button = std::make_shared<ButtonWidget>(S(x), S(y), S(w), S(h), label,
            [action] { if (action) action(); });
        button->setTextScale(textScale);
        button->setActive(action != nullptr);
        addButton(std::move(button));
    };

    // Java GameMenuScreen.initWidgets(): 204px-wide Back to Game, then two
    // columns of 98px buttons, then the 204px Save/Disconnect row.
    addMenuButton(left, top + 24, 204, 20, translated("menu.returnToGame"), resume_);
    addMenuButton(left, top + 48, 98, 20, translated("gui.advancements"), advancements_);
    addMenuButton(center, top + 48, 98, 20, translated("gui.stats"), stats_);
    addMenuButton(left, top + 72, 98, 20, translated("menu.sendFeedback"), feedback_);
    addMenuButton(center, top + 72, 98, 20, translated("menu.reportBugs"), reportBugs_);
    addMenuButton(left, top + 96, 98, 20, translated("menu.options"), options_);
    addMenuButton(center, top + 96, 98, 20, translated("menu.shareToLan"), shareToLan_);
    addMenuButton(left, top + 120, 204, 20,
                  quitLabel_.empty() ? translated("menu.returnToMenu") : quitLabel_,
                  returnToTitle_);
}

void GameMenuScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    const DrawContext virtualDraw = virtualContext(context);
    // Java Screen.renderBackground(): translucent dark gradient while a world
    // is loaded (the pause menu keeps rendering over the frozen world).
    if (virtualDraw.fill) {
        virtualDraw.fill(0, 0, uiWidth_, uiHeight_ / 2, 0xc0101010u);
        virtualDraw.fill(0, uiHeight_ / 2, uiWidth_, uiHeight_ - uiHeight_ / 2, 0xe0202020u);
    }
    if (virtualDraw.text) {
        virtualDraw.text(translated("menu.game"), uiWidth_ / 2, 40,
                         0xffffffffu, true, 1);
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
