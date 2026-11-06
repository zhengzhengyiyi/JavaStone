#pragma once

#include "network/Packets.h"
#include "entity/PassiveAnimalEntity.h"

#include <filesystem>
#include <memory>

namespace Render {

class WorldRenderer;

class GameRenderer {
public:
    GameRenderer();
    ~GameRenderer();

    void initialize(const std::filesystem::path& assetRoot = "assets");
    void markChunkDirty(int chunkX, int chunkZ);
    void render(std::shared_ptr<const network::WorldSnapshot> world, int width, int height,
                double cameraX, double cameraY, double cameraZ, float cameraYaw, float cameraPitch,
                float fieldOfView,
                double cameraEyeHeight,
                double playerX, double playerY, double playerZ, float playerYaw,
                float limbAngle, float limbDistance, bool renderPlayer, bool playerSneaking,
                bool renderHand, int mainHandItem, int offHandItem, float handSwing,
                const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals,
                bool hasBlockTarget, int targetX, int targetY, int targetZ,
                bool hasBreakingTarget, int breakingX, int breakingY, int breakingZ,
                int breakingStage);
    void shutdown();
    // True while a background mesh build is in progress for the current snapshot
    bool isMeshPending() const;

private:
    std::unique_ptr<WorldRenderer> worldRenderer_;
};

}
