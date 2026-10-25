#pragma once

#include "client/gui/Screen.h"

#include <functional>
#include <memory>

namespace Client::Gui {

class GameMenuScreen final : public Screen {
public:
    using Action = std::function<void()>;

    GameMenuScreen(Action resume, Action options, Action returnToTitle);
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool keyPressed(int key) override;
    bool shouldCloseOnEscape() const override { return false; }

protected:
    void initWidgets() override;

private:
    Action resume_;
    Action options_;
    Action returnToTitle_;
};

}