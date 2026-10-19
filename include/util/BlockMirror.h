#pragma once

#include <string>

namespace util {

/**
 * BlockMirror represents how a block can be mirrored.
 */
enum class BlockMirror {
    NONE,
    LEFT_RIGHT,
    FRONT_BACK
};

inline BlockMirror mirror(BlockMirror mirror) {
    return mirror;
}

inline std::string blockMirrorToString(BlockMirror mirror) {
    switch (mirror) {
        case BlockMirror::NONE: return "none";
        case BlockMirror::LEFT_RIGHT: return "left_right";
        case BlockMirror::FRONT_BACK: return "front_back";
        default: return "unknown";
    }
}

} // namespace util
