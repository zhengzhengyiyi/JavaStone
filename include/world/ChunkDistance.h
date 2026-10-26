#pragma once

#include <algorithm>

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
};

} // namespace world