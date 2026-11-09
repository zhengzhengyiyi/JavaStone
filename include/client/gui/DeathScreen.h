#pragma once

#include "client/gui/Screen.h"

#include <functional>
#include <string>

namespace Client::Gui {

// Mirrors Java's DeathScreen (net.minecraft.client.gui.screen.DeathScreen):
// dark-red gradient, enlarged title, optional death message, score line and
// two buttons that stay disabled for the first 20 ticks.
class DeathScreen final : public Screen {
public:
    using Action = std::function<void()>;

    DeathScreen(std::string message, bool isHardcore, Action onRespawn, Action onQuitToTitle);

    void initWidgets() override;
    void tick() override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool shouldCloseOnEscape() const override { return false; }
    // Java's DeathScreen.isPauseScreen() returns false: the world keeps
    // simulating behind the death overlay.
    bool pausesGame() const override { return false; }

private:
    int ticksSinceDeath_ = 0;
    std::string message_;
    bool isHardcore_ = false;
    Action onRespawn_;
    Action onQuitToTitle_;
};

}
