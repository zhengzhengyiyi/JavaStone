#pragma once

#include "network/Packets.h"
#include "render/PlayerEntityRenderer.h"

#include <filesystem>
#include <memory>

namespace Render {

class BlockRenderer;

class WorldRenderer {
public:
    WorldRenderer();
    ~WorldRenderer();

    void initialize(const std::filesystem::path& assetRoot);
    void render(std::shared_ptr<const network::WorldSnapshot> world, int width, int height,
                double cameraX, double cameraY, double cameraZ, double cameraEyeHeight,
                float cameraYaw, float cameraPitch,
                double playerX, double playerY, double playerZ, float playerYaw,
                float limbAngle, float limbDistance, bool renderPlayer);
    void shutdown();
    bool isMeshPending() const;

private:
    std::unique_ptr<BlockRenderer> blockRenderer_;
    PlayerEntityRenderer playerRenderer_;
    bool initialized_ = false;
};

}