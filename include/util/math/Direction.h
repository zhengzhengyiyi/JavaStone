#pragma once

#include <array>
#include <string>

namespace util {
namespace math {

/**
 * Direction represents the 6 cardinal directions in 3D space.
 */
enum class Direction {
    DOWN,
    UP,
    NORTH,
    SOUTH,
    WEST,
    EAST
};

class DirectionUtils {
public:
    static const std::array<Direction, 6> ALL;
    static const std::array<Direction, 4> HORIZONTAL;

    static Direction getOpposite(Direction direction);
    static Direction rotateClockwise(Direction direction);
    static Direction rotateCounterclockwise(Direction direction);
    static std::string toString(Direction direction);
    static int getOffsetX(Direction direction);
    static int getOffsetY(Direction direction);
    static int getOffsetZ(Direction direction);
};

// Static member initialization
inline const std::array<Direction, 6> DirectionUtils::ALL = {
    Direction::DOWN, Direction::UP, Direction::NORTH,
    Direction::SOUTH, Direction::WEST, Direction::EAST
};

inline const std::array<Direction, 4> DirectionUtils::HORIZONTAL = {
    Direction::NORTH, Direction::SOUTH, Direction::WEST, Direction::EAST
};

} // namespace math
} // namespace util
