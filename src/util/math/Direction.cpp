#include "util/math/Direction.h"
#include <string>

namespace util {
namespace math {

Direction DirectionUtils::getOpposite(Direction direction) {
    switch (direction) {
        case Direction::DOWN: return Direction::UP;
        case Direction::UP: return Direction::DOWN;
        case Direction::NORTH: return Direction::SOUTH;
        case Direction::SOUTH: return Direction::NORTH;
        case Direction::WEST: return Direction::EAST;
        case Direction::EAST: return Direction::WEST;
        default: return Direction::DOWN;
    }
}

Direction DirectionUtils::rotateClockwise(Direction direction) {
    switch (direction) {
        case Direction::NORTH: return Direction::EAST;
        case Direction::EAST: return Direction::SOUTH;
        case Direction::SOUTH: return Direction::WEST;
        case Direction::WEST: return Direction::NORTH;
        default: return direction;
    }
}

Direction DirectionUtils::rotateCounterclockwise(Direction direction) {
    switch (direction) {
        case Direction::NORTH: return Direction::WEST;
        case Direction::WEST: return Direction::SOUTH;
        case Direction::SOUTH: return Direction::EAST;
        case Direction::EAST: return Direction::NORTH;
        default: return direction;
    }
}

std::string DirectionUtils::toString(Direction direction) {
    switch (direction) {
        case Direction::DOWN: return "down";
        case Direction::UP: return "up";
        case Direction::NORTH: return "north";
        case Direction::SOUTH: return "south";
        case Direction::WEST: return "west";
        case Direction::EAST: return "east";
        default: return "unknown";
    }
}

int DirectionUtils::getOffsetX(Direction direction) {
    switch (direction) {
        case Direction::WEST: return -1;
        case Direction::EAST: return 1;
        default: return 0;
    }
}

int DirectionUtils::getOffsetY(Direction direction) {
    switch (direction) {
        case Direction::DOWN: return -1;
        case Direction::UP: return 1;
        default: return 0;
    }
}

int DirectionUtils::getOffsetZ(Direction direction) {
    switch (direction) {
        case Direction::NORTH: return -1;
        case Direction::SOUTH: return 1;
        default: return 0;
    }
}

} // namespace math
} // namespace util
