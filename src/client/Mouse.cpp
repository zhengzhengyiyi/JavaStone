#include "client/Mouse.h"

namespace client {

std::string Mouse::buttonToString(Button button) {
    switch (button) {
        case Button::LEFT: return "left";
        case Button::RIGHT: return "right";
        case Button::MIDDLE: return "middle";
        case Button::BUTTON_4: return "button_4";
        case Button::BUTTON_5: return "button_5";
        default: return "unknown";
    }
}

Mouse::Button Mouse::stringToButton(const std::string& str) {
    if (str == "left") return Button::LEFT;
    if (str == "right") return Button::RIGHT;
    if (str == "middle") return Button::MIDDLE;
    if (str == "button_4") return Button::BUTTON_4;
    if (str == "button_5") return Button::BUTTON_5;
    return Button::LEFT;
}

} // namespace client
