#pragma once

#include <string>

namespace util {

/**
 * Arm represents which arm (left or right) is being used.
 */
enum class Arm {
    LEFT,
    RIGHT
};

inline Arm getOpposite(Arm arm) {
    return arm == Arm::LEFT ? Arm::RIGHT : Arm::LEFT;
}

inline std::string armToString(Arm arm) {
    return arm == Arm::LEFT ? "left" : "right";
}

} // namespace util
