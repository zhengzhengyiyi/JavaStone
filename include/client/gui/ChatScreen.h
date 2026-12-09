#pragma once

#include "client/gui/Screen.h"
#include "client/gui/ChatText.h"
#include "client/network/ClientPlayNetworkHandler.h"

#include <cstdint>
#include <deque>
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
    // Java keeps the chat history on the client (MinecraftClient.chatHistory),
    // shared across chat screens — a static deque gives the same lifetime.
    static std::deque<std::string>& history();
    using CloseCallback = std::function<void()>;
    using ChatHistoryProvider = std::function<std::vector<ChatMessage>()>;
    using CommandSourceProvider = std::function<server::command::CommandSource()>;
    using ChatLinkOpener = std::function<void(const std::string&)>;

    ChatScreen(std::shared_ptr<client::network::ClientPlayNetworkHandler> networkHandler,
               CloseCallback onClose,
               std::string initialText = {},
               bool autoSuggestions = true,
               ChatHistoryProvider chatHistoryProvider = {},
               CommandSourceProvider commandSourceProvider = {},
               ChatLinkOpener chatLinkOpener = {});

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
    ChatLinkOpener chatLinkOpener_;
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
    std::vector<ChatLinkRect> chatLinkRects_;
    // History navigation state: historyIndex_ < 0 = editing current input,
    // draftText_/draftCursor_ hold the in-progress text while recalling.
    int historyIndex_ = -1;
    std::string draftText_;
    int draftCursor_ = 0;
};

} // namespace Client::Gui
