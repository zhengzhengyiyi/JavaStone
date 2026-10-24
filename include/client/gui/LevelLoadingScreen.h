#pragma once

#include "client/gui/Screen.h"

#include <functional>
#include <memory>
#include <string>

namespace Client::Gui {

class LevelLoadingScreen : public Screen {
public:
    enum class Reason {
        NEW_WORLD,
        LOAD_WORLD
    };

    using CompletionCallback = std::function<void()>;

    LevelLoadingScreen(CompletionCallback onComplete, Reason reason = Reason::NEW_WORLD);

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    void tick() override;
    bool shouldCloseOnEscape() const override { return false; }

    void setProgress(float progress);

private:
    CompletionCallback onComplete_;
    Reason reason_;
    float progress_ = 0.0f;
    float smoothedProgress_ = 0.0f;
    bool completed_ = false;
};

}
