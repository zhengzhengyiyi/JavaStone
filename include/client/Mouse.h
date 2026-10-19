#pragma once

#include <string>

namespace client {

/**
 * Mouse represents mouse input handling.
 */
class Mouse {
public:
    enum class Button {
        LEFT,
        RIGHT,
        MIDDLE,
        BUTTON_4,
        BUTTON_5
    };

    static std::string buttonToString(Button button);
    static Button stringToButton(const std::string& str);
};

} // namespace client
