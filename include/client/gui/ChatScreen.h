#pragma once

#include "client/gui/Screen.h"
#include "client/network/ClientPlayNetworkHandler.h"

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace server::command {
struct CommandSource;
}

namespace Client::Gui {

/**
 * Chat screen for typing messages and commands
 * Mirrors net.minecraft.client.gui.screen.ChatScreen
 * Separated from InGameScreen to match Java structure
 */
class ChatScreen final : public Screen {
public:
    using CloseCallback = std::function<void()>;
    using ChatHistoryProvider = std::function<std::vector<std::string>()>;
    using CommandSourceProvider = std::function<server::command::CommandSource()>;

    ChatScreen(std::shared_ptr<client::network::ClientPlayNetworkHandler> networkHandler,
               CloseCallback onClose,
               std::string initialText = {},
               bool autoSuggestions = true,
               ChatHistoryProvider chatHistoryProvider = {},
               CommandSourceProvider commandSourceProvider = {});

    void init(int width, int height) override;
    void tick() override;
    void render(const DrawContext& context, double mouseX, double mouseY) override;
    bool keyPressed(int key) override;
    bool charTyped(char character) override;
    bool mouseClicked(double mouseX, double mouseY, int button) override;
    bool shouldCloseOnEscape() const override { return true; }

private:
    void sendMessage();
    void updateSuggestions();
    void applySelectedSuggestion();

    std::shared_ptr<client::network::ClientPlayNetworkHandler> networkHandler_;
    CloseCallback onClose_;
    ChatHistoryProvider chatHistoryProvider_;
    CommandSourceProvider commandSourceProvider_;
    std::string inputText_;
    int cursorPosition_ = 0;
    bool autoSuggestions_ = true;
    bool serverSuggestions_ = false;
    std::int32_t completionId_ = 0;
    std::string lastRequestedText_;
    std::vector<std::string> suggestions_;
    std::size_t selectedSuggestion_ = 0;
    std::size_t suggestionWindowStart_ = 0;
    int suggestionPanelY_ = 0;
    int suggestionPanelHeight_ = 0;
    int suggestionPanelWidth_ = 0;
};

} // namespace Client::Gui
