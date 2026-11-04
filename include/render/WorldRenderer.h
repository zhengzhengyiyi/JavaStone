#pragma once

#include "network/Packets.h"
#include "render/PlayerEntityRenderer.h"

#include <array>
#include <filesystem>
#include <memory>

namespace Render {

class BlockRenderer;

class WorldRenderer {
public:
    WorldRenderer();
    ~WorldRenderer();

    void initialize(const std::filesystem::path& assetRoot);
    void markChunkDirty(int chunkX, int chunkZ);
    void render(std::shared_ptr<const network::WorldSnapshot> world, int width, int height,
                double cameraX, double cameraY, double cameraZ, double cameraEyeHeight,
                float cameraYaw, float cameraPitch, float fieldOfView,
                double playerX, double playerY, double playerZ, float playerYaw,
                float limbAngle, float limbDistance, bool renderPlayer, bool playerSneaking,
                bool hasBlockTarget, int targetX, int targetY, int targetZ);
    void shutdown();
    bool isMeshPending() const;

private:
    std::unique_ptr<BlockRenderer> blockRenderer_;
    std::unique_ptr<class ShaderProgram> selectionProgram_;
    PlayerEntityRenderer playerRenderer_;
    unsigned int selectionVertexArray_ = 0;
    unsigned int selectionVertexBuffer_ = 0;
    bool initialized_ = false;
};

}