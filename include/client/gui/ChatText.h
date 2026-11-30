#pragma once

#include "client/gui/Screen.h"
#include "util/text/TextPackage.h"

#include <optional>
#include <string>
#include <vector>

namespace Client::Gui {

// A chat line keeps both the flattened display text and the original JSON
// component so click/hover styles survive protocol translation.
struct ChatMessage {
    std::string text;
    std::string componentJson;
    mutable Texts::Text::Ptr component;
};

struct ChatLinkRect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    bool clickable = false;
    Texts::ClickEvent::Action action = Texts::ClickEvent::Action::SUGGEST_COMMAND;
    std::string value;
    std::optional<std::string> insertion;
};

void prepareChatMessage(const ChatMessage& message);
std::string chatMessageDisplay(const ChatMessage& message);
void collectChatLinks(const ChatMessage& message, int x, int y, int rowHeight,
                      int scale, const DrawContext& context,
                      std::vector<ChatLinkRect>& out);
bool openChatUrl(const std::string& url);

} // namespace Client::Gui
