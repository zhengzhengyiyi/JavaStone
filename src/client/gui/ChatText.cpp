#include "client/gui/ChatText.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace Client::Gui {
namespace {

std::string lower(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
        return static_cast<char>(std::tolower(c));
    });
    return value;
}

std::string shellQuote(const std::string& value) {
    std::string result = "'";
    for (char c : value) {
        if (c == '\'') result += "'\\''";
        else result.push_back(c);
    }
    result.push_back('\'');
    return result;
}

} // namespace

void prepareChatMessage(const ChatMessage& message) {
    if (message.component || message.componentJson.empty()) return;
    try {
        message.component = Texts::Text::Serializer::fromJson(message.componentJson);
    } catch (...) {
        message.component.reset();
    }
}

std::string chatMessageDisplay(const ChatMessage& message) {
    prepareChatMessage(message);
    if (message.component) return message.component->asFormattedString();
    return message.text;
}

void collectChatLinks(const ChatMessage& message, int x, int y, int rowHeight,
                      int scale, const DrawContext& context,
                      std::vector<ChatLinkRect>& out) {
    prepareChatMessage(message);
    if (!message.component || !context.textWidth) return;

    int cursorX = x;
    for (const Texts::Text* node : message.component->stream()) {
        const std::string content = node->asString();
        const int width = context.textWidth(content, scale);
        if (width > 0) {
            const auto click = node->getStyle().getClickEvent();
            const auto insertion = node->getStyle().getInsertion();
            if (click || insertion) {
                ChatLinkRect rect;
                rect.x = cursorX;
                rect.y = y;
                rect.width = width;
                rect.height = rowHeight;
                rect.clickable = click != nullptr;
                if (click) {
                    rect.action = click->getAction();
                    rect.value = click->getValue();
                }
                rect.insertion = insertion;
                out.push_back(std::move(rect));
            }
        }
        cursorX += width;
    }
}

bool openChatUrl(const std::string& url) {
    const std::size_t schemeEnd = url.find("://");
    if (schemeEnd == std::string::npos) return false;
    const std::string scheme = lower(url.substr(0, schemeEnd));
    if (scheme != "http" && scheme != "https") return false;

#if defined(_WIN32)
    const std::string command = "cmd /c start \"\" \"" + url + "\"";
#else
    const char* opener =
#if defined(__APPLE__)
        "open";
#else
        "xdg-open";
#endif
    const std::string command = std::string(opener) + " " + shellQuote(url);
#endif
    return std::system(command.c_str()) == 0;
}

} // namespace Client::Gui
