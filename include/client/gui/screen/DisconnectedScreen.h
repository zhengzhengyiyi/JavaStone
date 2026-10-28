#pragma once

#include "client/gui/Screen.h"

#include <memory>
#include <string>

namespace Client::Gui {

/**
 * Disconnected screen for connection failures
 * Mirrors net.minecraft.client.gui.screen.DisconnectedScreen
 */
class DisconnectedScreen final : public Screen {
public:
    DisconnectedScreen(std::shared_ptr<Screen> parent, const std::string& title, const std::string& reason);

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool shouldCloseOnEscape() const override { return false; }

protected:
    void initWidgets() override;

private:
    std::shared_ptr<Screen> parent_;
    std::string reason_;
    int reasonHeight_ = 0;
};

} // namespace Client::Gui
