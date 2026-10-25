#pragma once

#include "network/Packets.h"

#include <filesystem>
#include <memory>

namespace Render {

class BlockRenderer;

class GameRenderer {
public:
    GameRenderer();
    ~GameRenderer();

    void initialize(const std::filesystem::path& assetRoot = "assets");
    void render(std::shared_ptr<const network::WorldSnapshot> world, int width, int height,
                double playerX, double playerY, double playerZ, float yaw, float pitch);
    void shutdown();
    // True while a background mesh build is in progress for the current snapshot
    bool isMeshPending() const;

private:
    std::unique_ptr<BlockRenderer> blockRenderer_;
};

}
