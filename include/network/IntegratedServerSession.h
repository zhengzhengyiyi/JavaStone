#pragma once

#include <cstdint>
#include <string>

namespace network { struct WorldSnapshot; }

namespace network {

class IntegratedServerSession {
public:
    static bool establish(const std::string& playerName, std::int32_t entityId, std::int32_t gameMode,
                          std::int64_t worldSeed, double playerX, double playerY, double playerZ,
                          int renderDistance,
                          WorldSnapshot& snapshot, std::string& error);
};

}