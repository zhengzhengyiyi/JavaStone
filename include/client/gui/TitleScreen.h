#pragma once

#include "client/gui/Screen.h"

#include <functional>
#include <optional>

namespace Client::Gui {

class TitleScreen final : public Screen {
public:
    enum class Action { Singleplayer, Multiplayer, Options, Quit };
    using ActionHandler = std::function<void(Action)>;

    explicit TitleScreen(ActionHandler actionHandler = {});

    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool shouldCloseOnEscape() const override;
    std::optional<Action> getLastAction() const;

protected:
    void initWidgets() override;

private:
    void activate(Action action);

    ActionHandler actionHandler_;
    std::optional<Action> lastAction_;
};

}