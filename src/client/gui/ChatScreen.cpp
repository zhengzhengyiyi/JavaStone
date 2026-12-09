#include "client/gui/ChatScreen.h"
#include "server/command/CommandSuggestion.h"
#include "server/command/LocateCommand.h"
#include "render/Window.h"

#include <GLFW/glfw3.h>
#include <algorithm>
#include <array>

namespace Client::Gui {

namespace {
std::deque<std::string> g_chatHistory;
}

std::deque<std::string>& ChatScreen::history() {
    return g_chatHistory;
}

ChatScreen::ChatScreen(std::shared_ptr<client::network::ClientPlayNetworkHandler> networkHandler,
                       CloseCallback onClose,
                       std::string initialText,
                       bool autoSuggestions,
                       ChatHistoryProvider chatHistoryProvider,
                       CommandSourceProvider commandSourceProvider,
                       ChatLinkOpener chatLinkOpener)
    : Screen("chat")
    , networkHandler_(std::move(networkHandler))
    , onClose_(std::move(onClose))
    , chatHistoryProvider_(std::move(chatHistoryProvider))
    , commandSourceProvider_(std::move(commandSourceProvider))
    , chatLinkOpener_(std::move(chatLinkOpener))
    , inputText_(std::move(initialText))
    , cursorPosition_(static_cast<int>(inputText_.size()))
    , autoSuggestions_(autoSuggestions) {
    serverSuggestions_ = networkHandler_ && networkHandler_->usesVanillaJavaProtocol();
    updateSuggestions();
}

void ChatScreen::init(int width, int height) {
    Screen::init(width, height);
}

void ChatScreen::tick() {
    Screen::tick();
    if (!serverSuggestions_ || !networkHandler_) return;
    const auto result = networkHandler_->pollCommandSuggestions();
    if (!result || result->completionId != completionId_ || inputText_ != lastRequestedText_) {
        return;
    }
    const std::int32_t start = result->start;
    const std::int32_t length = result->length;
    if (start < 0 || length < 0 ||
        static_cast<std::size_t>(start) > inputText_.size() ||
        static_cast<std::size_t>(start + length) > inputText_.size()) {
        return;
    }
    suggestions_.clear();
    suggestions_.reserve(result->suggestions.size());
    const std::string prefix = inputText_.substr(0, static_cast<std::size_t>(start));
    const std::string suffix = inputText_.substr(static_cast<std::size_t>(start + length));
    for (const std::string& suggestion : result->suggestions) {
        suggestions_.push_back(prefix + suggestion + suffix);
    }
    selectedSuggestion_ = 0;
    suggestionWindowStart_ = 0;
}

void ChatScreen::render(const DrawContext& context, double mouseX, double mouseY) {
    constexpr int inputFontScale = 2;
    constexpr int inputHeight = 28 * inputFontScale;
    constexpr int suggestionFontScale = 2;
    constexpr int rowHeight = 16 * suggestionFontScale;
    constexpr int maxVisibleSuggestions = 5;
    const int inputY = height_ - inputHeight - 4;

    chatLinkRects_.clear();
    if (context.fill && context.text && chatHistoryProvider_) {
        const auto messages = chatHistoryProvider_();
        constexpr int historyFontScale = 2;
        constexpr int historyRowHeight = 20;
        const int maxHistoryMessages = std::min(10, std::max(0, (inputY - 8) / historyRowHeight));
        int chatY = inputY - historyRowHeight - 4;
        int displayed = 0;
        for (auto message = messages.rbegin(); message != messages.rend() && displayed < maxHistoryMessages;
             ++message, ++displayed, chatY -= historyRowHeight) {
            const std::string display = chatMessageDisplay(*message);
            const int textWidth = context.textWidth
                ? context.textWidth(display, historyFontScale)
                : static_cast<int>(display.size()) * 6 * historyFontScale;
            context.fill(2, chatY - 2, std::min(width_ - 4, textWidth + 6), historyRowHeight, 0x80000000u);
            context.text(display, 4, chatY, 0xffffffffu, false, historyFontScale);
            collectChatLinks(*message, 4, chatY - 2, historyRowHeight,
                             historyFontScale, context, chatLinkRects_);
        }
    }

    if (context.fill) {
        context.fill(4, inputY, width_ - 8, inputHeight, 0xd0101010u);
    }
    if (context.text) {
        const std::string beforeCursor = "> " + inputText_.substr(0, static_cast<std::size_t>(cursorPosition_));
        const int textY = inputY + (inputHeight - 8 * inputFontScale) / 2;
        context.text("> " + inputText_, 10, textY, 0xffffffffu, false, inputFontScale);
        const int cursorOffset = context.textWidth
            ? context.textWidth(beforeCursor, inputFontScale)
            : static_cast<int>(beforeCursor.size()) * 6 * inputFontScale;
        if (context.fill) {
            context.fill(10 + cursorOffset, inputY + (inputHeight - 14 * inputFontScale) / 2,
                         inputFontScale, 14 * inputFontScale, 0xffffffffu);
        }
    }

    const std::size_t remainingSuggestions = suggestionWindowStart_ < suggestions_.size()
        ? suggestions_.size() - suggestionWindowStart_
        : 0;
    const int visibleCount = std::min(static_cast<int>(remainingSuggestions), maxVisibleSuggestions);
    suggestionPanelHeight_ = visibleCount * rowHeight;
    suggestionPanelY_ = inputY - suggestionPanelHeight_ - 4;
    suggestionPanelWidth_ = 0;
    if (visibleCount == 0) return;

    for (int index = 0; index < visibleCount; ++index) {
        const auto suggestionIndex = suggestionWindowStart_ + static_cast<std::size_t>(index);
        const int measuredWidth = context.textWidth
            ? context.textWidth(suggestions_[suggestionIndex], suggestionFontScale)
            : static_cast<int>(suggestions_[suggestionIndex].size()) * 6 * suggestionFontScale;
        suggestionPanelWidth_ = std::max(suggestionPanelWidth_, measuredWidth + 12 * suggestionFontScale);
    }
    suggestionPanelWidth_ = std::min(suggestionPanelWidth_, std::max(width_ - 8, 0));
    if (context.fill) {
        context.fill(4, suggestionPanelY_, suggestionPanelWidth_, suggestionPanelHeight_, 0xe0101010u);
    }
    if (!context.text) return;
    for (int index = 0; index < visibleCount; ++index) {
        const auto suggestionIndex = suggestionWindowStart_ + static_cast<std::size_t>(index);
        const unsigned int color = suggestionIndex == selectedSuggestion_ ? 0xffffff55u : 0xffccccccu;
        if (context.fill && suggestionIndex == selectedSuggestion_) {
            context.fill(4, suggestionPanelY_ + index * rowHeight, suggestionPanelWidth_, rowHeight,
                         0x70505050u);
        }
        const int textY = suggestionPanelY_ + index * rowHeight + (rowHeight - 8 * suggestionFontScale) / 2;
        context.text(suggestions_[suggestionIndex], 9, textY, color, false, suggestionFontScale);
    }
}

bool ChatScreen::keyPressed(int key) {
    // Ctrl+C / Ctrl+X / Ctrl+V clipboard support (whole input, no selection).
    if (Render::Window::isControlDown()) {
        if (key == GLFW_KEY_C || key == GLFW_KEY_X) {
            Render::Window::setClipboardText(inputText_);
            if (key == GLFW_KEY_X) {
                inputText_.clear();
                cursorPosition_ = 0;
                historyIndex_ = -1;
                updateSuggestions();
            }
            return true;
        }
        if (key == GLFW_KEY_V) {
            std::string pasted = Render::Window::getClipboardText();
            pasted.erase(std::remove_if(pasted.begin(), pasted.end(),
                [](char c) { return c < 32 || c > 126; }), pasted.end());
            if (!pasted.empty()) {
                inputText_.insert(static_cast<std::size_t>(cursorPosition_), pasted);
                cursorPosition_ += static_cast<int>(pasted.size());
                updateSuggestions();
            }
            return true;
        }
    }
    if (key == GLFW_KEY_ENTER || key == GLFW_KEY_KP_ENTER) {
        sendMessage();
        return true;
    }
    if (key == GLFW_KEY_ESCAPE) {
        if (!suggestions_.empty()) {
            suggestions_.clear();
            suggestionWindowStart_ = 0;
            return true;
        }
        if (onClose_) onClose_();
        return true;
    }
    if (key == GLFW_KEY_BACKSPACE) {
        if (cursorPosition_ > 0) {
            inputText_.erase(static_cast<std::size_t>(cursorPosition_ - 1), 1);
            cursorPosition_--;
            historyIndex_ = -1;
            updateSuggestions();
        }
        return true;
    }
    if (key == GLFW_KEY_DELETE) {
        if (cursorPosition_ < static_cast<int>(inputText_.size())) {
            inputText_.erase(static_cast<std::size_t>(cursorPosition_), 1);
            historyIndex_ = -1;
            updateSuggestions();
        }
        return true;
    }
    if (key == GLFW_KEY_LEFT) {
        cursorPosition_ = std::max(0, cursorPosition_ - 1);
        updateSuggestions();
        return true;
    }
    if (key == GLFW_KEY_RIGHT) {
        cursorPosition_ = std::min(static_cast<int>(inputText_.size()), cursorPosition_ + 1);
        updateSuggestions();
        return true;
    }
    if (key == GLFW_KEY_HOME) {
        cursorPosition_ = 0;
        updateSuggestions();
        return true;
    }
    if (key == GLFW_KEY_END) {
        cursorPosition_ = static_cast<int>(inputText_.size());
        updateSuggestions();
        return true;
    }
    if (key == GLFW_KEY_TAB && !suggestions_.empty()) {
        applySelectedSuggestion();
        return true;
    }
    if (key == GLFW_KEY_UP || key == GLFW_KEY_DOWN) {
        if (!suggestions_.empty()) {
            const auto count = suggestions_.size();
            selectedSuggestion_ = key == GLFW_KEY_UP
                ? (selectedSuggestion_ + count - 1) % count
                : (selectedSuggestion_ + 1) % count;
            if (selectedSuggestion_ < suggestionWindowStart_) {
                suggestionWindowStart_ = selectedSuggestion_;
            } else if (selectedSuggestion_ >= suggestionWindowStart_ + 5) {
                suggestionWindowStart_ = selectedSuggestion_ - 4;
            }
            return true;
        }
        // Java ChatScreen: up/down recalls the sent-message history.
        auto& history = ChatScreen::history();
        if (history.empty()) return false;
        const int lastIndex = static_cast<int>(history.size()) - 1;
        if (key == GLFW_KEY_UP) {
            if (historyIndex_ < 0) {
                draftText_ = inputText_;
                draftCursor_ = cursorPosition_;
                historyIndex_ = lastIndex;
            } else if (historyIndex_ > 0) {
                --historyIndex_;
            }
        } else if (historyIndex_ >= 0) {
            if (historyIndex_ < lastIndex) {
                ++historyIndex_;
            } else {
                historyIndex_ = -1;
                inputText_ = draftText_;
                cursorPosition_ = draftCursor_;
                updateSuggestions();
                return true;
            }
        }
        if (historyIndex_ >= 0) {
            inputText_ = history[static_cast<std::size_t>(historyIndex_)];
            cursorPosition_ = static_cast<int>(inputText_.size());
            updateSuggestions();
        }
        return true;
    }
    return false;
}

bool ChatScreen::charTyped(char character) {
    if (static_cast<unsigned char>(character) < 32 || character == 127) return false;
    inputText_.insert(static_cast<std::size_t>(cursorPosition_), 1, character);
    cursorPosition_++;
    historyIndex_ = -1;
    updateSuggestions();
    return true;
}

bool ChatScreen::mouseClicked(double mouseX, double mouseY, int button) {
    if (button == 0) {
        const bool shiftDown = Render::Window::isKeyDownGlobal(GLFW_KEY_LEFT_SHIFT) ||
                               Render::Window::isKeyDownGlobal(GLFW_KEY_RIGHT_SHIFT);
        for (const ChatLinkRect& rect : chatLinkRects_) {
            if (mouseX < rect.x || mouseX >= rect.x + rect.width ||
                mouseY < rect.y || mouseY >= rect.y + rect.height) {
                continue;
            }
            if (shiftDown) {
                if (rect.insertion) {
                    inputText_.insert(static_cast<std::size_t>(cursorPosition_), *rect.insertion);
                    cursorPosition_ += static_cast<int>(rect.insertion->size());
                    updateSuggestions();
                }
                return true;
            }
            if (!rect.clickable) continue;
            switch (rect.action) {
            case Texts::ClickEvent::Action::SUGGEST_COMMAND:
                inputText_ = rect.value;
                cursorPosition_ = static_cast<int>(inputText_.size());
                updateSuggestions();
                break;
            case Texts::ClickEvent::Action::RUN_COMMAND:
                if (networkHandler_) networkHandler_->sendChatMessage(rect.value);
                break;
            case Texts::ClickEvent::Action::OPEN_URL:
                if (chatLinkOpener_) chatLinkOpener_(rect.value);
                else openChatUrl(rect.value);
                break;
            case Texts::ClickEvent::Action::CHANGE_PAGE:
            case Texts::ClickEvent::Action::OPEN_FILE:
                break;
            }
            return true;
        }
    }
    if (button != 0 || suggestions_.empty() || mouseX < 4 || mouseX >= 4 + suggestionPanelWidth_ ||
        mouseY < suggestionPanelY_ || mouseY >= suggestionPanelY_ + suggestionPanelHeight_) {
        return false;
    }
    const int row = static_cast<int>(mouseY - suggestionPanelY_) / 32;
    const std::size_t remainingSuggestions = suggestionWindowStart_ < suggestions_.size()
        ? suggestions_.size() - suggestionWindowStart_
        : 0;
    const int visibleCount = std::min(static_cast<int>(remainingSuggestions), 5);
    if (row >= 0 && row < visibleCount) {
        selectedSuggestion_ = suggestionWindowStart_ + static_cast<std::size_t>(row);
        applySelectedSuggestion();
    }
    return true;
}

void ChatScreen::updateSuggestions() {
    suggestions_.clear();
    selectedSuggestion_ = 0;
    suggestionWindowStart_ = 0;
    if (!autoSuggestions_ || cursorPosition_ != static_cast<int>(inputText_.size()) || inputText_.empty() ||
        inputText_.front() != '/') {
        return;
    }

    if (serverSuggestions_ && networkHandler_) {
        // Local literal completions from the server's command tree give
        // instant feedback (including server-added commands); the server
        // request below still supplies argument suggestions.
        suggestions_ = networkHandler_->commandTreeLiteralSuggestions(inputText_);
        selectedSuggestion_ = 0;
        suggestionWindowStart_ = 0;
        if (inputText_ != lastRequestedText_) {
            lastRequestedText_ = inputText_;
            ++completionId_;
            networkHandler_->requestCommandCompletions(completionId_, inputText_);
        }
        return;
    }

    // Use the dynamic suggestion registry
    server::command::CommandSource source;
    if (commandSourceProvider_) {
        source = commandSourceProvider_();
    }

    suggestions_ = server::command::CommandSuggestionRegistry::getInstance()
        .getSuggestions(inputText_, cursorPosition_, source);
}

void ChatScreen::applySelectedSuggestion() {
    if (suggestions_.empty()) return;
    inputText_ = suggestions_[selectedSuggestion_];
    // A bare "/command" completion gets a trailing space so arguments can
    // be typed immediately; multi-token suggestions already contain one.
    if (inputText_.size() > 1 && inputText_.front() == '/' &&
        inputText_.find(' ', 1) == std::string::npos) {
        inputText_ += ' ';
    }
    cursorPosition_ = static_cast<int>(inputText_.size());
    updateSuggestions();
}

void ChatScreen::sendMessage() {
    if (!inputText_.empty()) {
        // Java ChatScreen#method_2004 — every sent line joins the history
        // (capped at 100).
        auto& history = ChatScreen::history();
        history.push_back(inputText_);
        while (history.size() > 100) history.pop_front();
    }
    if (!inputText_.empty() && networkHandler_) {
        networkHandler_->sendChatMessage(inputText_);
        inputText_.clear();
        cursorPosition_ = 0;
    }
    if (onClose_) onClose_();
}

} // namespace Client::Gui
