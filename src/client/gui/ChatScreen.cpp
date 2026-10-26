#include "client/gui/ChatScreen.h"
#include "render/Window.h"

#include <GLFW/glfw3.h>

namespace Client::Gui {

ChatScreen::ChatScreen(std::shared_ptr<client::network::ClientPlayNetworkHandler> networkHandler,
                       CloseCallback onClose)
    : Screen("chat")
    , networkHandler_(std::move(networkHandler))
    , onClose_(std::move(onClose)) {
}

void ChatScreen::init(int width, int height) {
    Screen::init(width, height);
}

void ChatScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    // Draw chat background
    context.fill(2, height_ - 14, width_ - 4, 12, 0x80000000);

    // Draw input text
    context.text("> " + inputText_, 4, height_ - 12, 0xFFFFFFFF, false, 0);
}

bool ChatScreen::keyPressed(int key) {
    if (key == GLFW_KEY_ENTER) {
        sendMessage();
        return true;
    } else if (key == GLFW_KEY_BACKSPACE) {
        if (!inputText_.empty() && cursorPosition_ > 0) {
            inputText_.erase(cursorPosition_ - 1, 1);
            cursorPosition_--;
        }
        return true;
    } else if (key == GLFW_KEY_ESCAPE) {
        if (onClose_) onClose_();
        return true;
    }
    return false;
}

bool ChatScreen::charTyped(char character) {
    inputText_.insert(cursorPosition_, 1, character);
    cursorPosition_++;
    return true;
}

void ChatScreen::sendMessage() {
    if (!inputText_.empty() && networkHandler_) {
        networkHandler_->sendChatMessage(inputText_);
        inputText_.clear();
        cursorPosition_ = 0;
    }
    if (onClose_) onClose_();
}

} // namespace Client::Gui
