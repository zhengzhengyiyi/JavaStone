#pragma once

#include "client/gui/Screen.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <string>

namespace Client::Gui {

class GameMenuScreen final : public Screen {
public:
    using Action = std::function<void()>;

    GameMenuScreen(Action resume, Action options, Action returnToTitle,
                   Action advancements = {}, Action stats = {},
                   Action feedback = {}, Action reportBugs = {},
                   Action shareToLan = {}, std::string quitLabel = {},
                   int guiScale = 0, bool pauseGame = true);
    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool keyPressed(int key) override;
    bool shouldCloseOnEscape() const override { return false; }
    // Java only pauses the integrated server in singleplayer; multiplayer
    // keeps simulating/rendering behind the pause overlay.
    bool pausesGame() const override { return pauseGame_; }

protected:
    void initWidgets() override;

private:
    DrawContext virtualContext(const DrawContext& context) const;
    int uiTextScale() const { return std::max(1, static_cast<int>(std::lround(uiScale_))); }

    Action resume_;
    Action options_;
    Action returnToTitle_;
    Action advancements_;
    Action stats_;
    Action feedback_;
    Action reportBugs_;
    Action shareToLan_;
    std::string quitLabel_;
    int guiScale_ = 0;
    bool pauseGame_ = true;
    float uiScale_ = 1.0f;
    int uiWidth_ = 854;
    int uiHeight_ = 480;
};

}