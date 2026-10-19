#pragma once

#include <string>

namespace util {

/**
 * BlockRotation represents how a block can be rotated.
 */
enum class BlockRotation {
    NONE,
    CLOCKWISE_90,
    CLOCKWISE_180,
    COUNTERCLOCKWISE_90
};

inline BlockRotation rotate(BlockRotation rotation) {
    switch (rotation) {
        case BlockRotation::NONE: return BlockRotation::CLOCKWISE_90;
        case BlockRotation::CLOCKWISE_90: return BlockRotation::CLOCKWISE_180;
        case BlockRotation::CLOCKWISE_180: return BlockRotation::COUNTERCLOCKWISE_90;
        case BlockRotation::COUNTERCLOCKWISE_90: return BlockRotation::NONE;
        default: return BlockRotation::NONE;
    }
}

inline std::string blockRotationToString(BlockRotation rotation) {
    switch (rotation) {
        case BlockRotation::NONE: return "none";
        case BlockRotation::CLOCKWISE_90: return "clockwise_90";
        case BlockRotation::CLOCKWISE_180: return "clockwise_180";
        case BlockRotation::COUNTERCLOCKWISE_90: return "counterclockwise_90";
        default: return "unknown";
    }
}

} // namespace util
