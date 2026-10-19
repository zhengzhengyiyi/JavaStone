#pragma once

#include <string>

namespace util {

/**
 * Formatting represents text formatting colors/styles.
 */
enum class Formatting {
    BLACK,
    DARK_BLUE,
    DARK_GREEN,
    DARK_AQUA,
    DARK_RED,
    DARK_PURPLE,
    GOLD,
    GRAY,
    DARK_GRAY,
    BLUE,
    GREEN,
    AQUA,
    RED,
    LIGHT_PURPLE,
    YELLOW,
    WHITE,
    OBFUSCATED,
    BOLD,
    STRIKETHROUGH,
    UNDERLINE,
    ITALIC,
    RESET
};

inline std::string formattingToString(Formatting formatting) {
    switch (formatting) {
        case Formatting::BLACK: return "black";
        case Formatting::DARK_BLUE: return "dark_blue";
        case Formatting::DARK_GREEN: return "dark_green";
        case Formatting::DARK_AQUA: return "dark_aqua";
        case Formatting::DARK_RED: return "dark_red";
        case Formatting::DARK_PURPLE: return "dark_purple";
        case Formatting::GOLD: return "gold";
        case Formatting::GRAY: return "gray";
        case Formatting::DARK_GRAY: return "dark_gray";
        case Formatting::BLUE: return "blue";
        case Formatting::GREEN: return "green";
        case Formatting::AQUA: return "aqua";
        case Formatting::RED: return "red";
        case Formatting::LIGHT_PURPLE: return "light_purple";
        case Formatting::YELLOW: return "yellow";
        case Formatting::WHITE: return "white";
        case Formatting::OBFUSCATED: return "obfuscated";
        case Formatting::BOLD: return "bold";
        case Formatting::STRIKETHROUGH: return "strikethrough";
        case Formatting::UNDERLINE: return "underline";
        case Formatting::ITALIC: return "italic";
        case Formatting::RESET: return "reset";
        default: return "unknown";
    }
}

inline bool isColor(Formatting formatting) {
    return formatting <= Formatting::WHITE;
}

} // namespace util
