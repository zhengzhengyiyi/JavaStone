#pragma once

#include <string>

namespace util {

/**
 * Rarity represents the rarity of an item.
 */
enum class Rarity {
    COMMON,
    UNCOMMON,
    RARE,
    EPIC
};

inline std::string rarityToString(Rarity rarity) {
    switch (rarity) {
        case Rarity::COMMON: return "common";
        case Rarity::UNCOMMON: return "uncommon";
        case Rarity::RARE: return "rare";
        case Rarity::EPIC: return "epic";
        default: return "unknown";
    }
}

inline Rarity stringToRarity(const std::string& str) {
    if (str == "common") return Rarity::COMMON;
    if (str == "uncommon") return Rarity::UNCOMMON;
    if (str == "rare") return Rarity::RARE;
    if (str == "epic") return Rarity::EPIC;
    return Rarity::COMMON;
}

} // namespace util
