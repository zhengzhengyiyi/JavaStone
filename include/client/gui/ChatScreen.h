#pragma once

#include "client/gui/Screen.h"
#include "client/network/ClientPlayNetworkHandler.h"

#include <functional>
#include <string>

namespace Client::Gui {

/**
 * Chat screen for typing messages and commands
 * Mirrors net.minecraft.client.gui.screen.ChatScreen
 * Separated from InGameScreen to match Java structure
 */
class ChatScreen final : public Screen {
public:
    using CloseCallback = std::function<void()>;

    ChatScreen(std::shared_ptr<client::network::ClientPlayNetworkHandler> networkHandler,
               CloseCallback onClose);

    void init(int width, int height) override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool keyPressed(int key) override;
    bool charTyped(char character) override;
    bool shouldCloseOnEscape() const override { return true; }

private:
    void sendMessage();

    std::shared_ptr<client::network::ClientPlayNetworkHandler> networkHandler_;
    CloseCallback onClose_;
    std::string inputText_;
    int cursorPosition_ = 0;
};

} // namespace Client::Gui
