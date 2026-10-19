#pragma once

#include <string>

namespace util {

/**
 * UseAction represents how an item can be used.
 */
enum class UseAction {
    NONE,
    EAT,
    DRINK,
    BLOCK,
    BOW,
    SPEAR,
    CROSSBOW,
    SWORD
};

inline std::string useActionToString(UseAction action) {
    switch (action) {
        case UseAction::NONE: return "none";
        case UseAction::EAT: return "eat";
        case UseAction::DRINK: return "drink";
        case UseAction::BLOCK: return "block";
        case UseAction::BOW: return "bow";
        case UseAction::SPEAR: return "spear";
        case UseAction::CROSSBOW: return "crossbow";
        case UseAction::SWORD: return "sword";
        default: return "unknown";
    }
}

} // namespace util
