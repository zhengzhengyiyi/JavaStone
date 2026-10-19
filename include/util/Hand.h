#pragma once

#include <string>

namespace util {

/**
 * Hand represents which hand (main or off) is being used.
 */
enum class Hand {
    MAIN_HAND,
    OFF_HAND
};

inline Hand getOpposite(Hand hand) {
    return hand == Hand::MAIN_HAND ? Hand::OFF_HAND : Hand::MAIN_HAND;
}

inline std::string handToString(Hand hand) {
    return hand == Hand::MAIN_HAND ? "main_hand" : "off_hand";
}

} // namespace util
