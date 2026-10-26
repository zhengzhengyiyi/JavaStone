#pragma once

#include <algorithm>
#include <cstdint>

namespace world {

class ChunkDistance {
public:
    static int clampClientViewDistance(int distance) {
        return std::clamp(distance, 3, 32);
    }

    static int getServerViewDistance(int clientViewDistance) {
        return std::max(2, clampClientViewDistance(clientViewDistance) - 2);
    }

    static int getServerWatchDistance(int clientViewDistance) {
        return std::clamp(getServerViewDistance(clientViewDistance) + 1, 3, 33);
    }

    static bool isWithinCircularViewDistance(int offsetX, int offsetZ, int radius) {
        if (radius < 0) return false;
        const std::int64_t x = offsetX;
        const std::int64_t z = offsetZ;
        const std::int64_t r = radius;
        return x * x + z * z <= r * r;
    }
};

} // namespace world