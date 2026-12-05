#pragma once

#include "network/Packets.h"
#include "entity/PassiveAnimalEntity.h"
#include "render/EnvironmentState.h"
#include "render/ItemEntityRenderer.h"
#include "render/ExplosionRenderer.h"

#include <filesystem>
#include <memory>
#include <utility>
#include <vector>

namespace Render {

class WorldRenderer;
struct RemotePlayerView;

class GameRenderer {
public:
    GameRenderer();
    ~GameRenderer();

    void initialize(const std::filesystem::path& assetRoot = "assets");
    void markChunkDirty(int chunkX, int chunkZ);
    void refreshAllChunks();
    void setMipmaps(int levels);
    void setExplosionParticles(std::vector<ExplosionParticleView> particles);
    void render(std::shared_ptr<const network::WorldSnapshot> world, int width, int height,
                const Render::RenderEnvironment& renderEnv,
                double cameraX, double cameraY, double cameraZ, float cameraYaw, float cameraPitch,
                float fieldOfView,
                double cameraEyeHeight,
                double playerX, double playerY, double playerZ, float playerYaw,
                float limbAngle, float limbDistance, bool renderPlayer, bool playerSneaking,
                bool renderHand, int mainHandItem, int offHandItem, float handSwing,
                const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals,
                const std::vector<std::shared_ptr<entity::ItemEntity>>& droppedItems,
                const std::vector<RemotePlayerView>& remotePlayers,
                const RemotePlayerView* selfView,
                bool hasBlockTarget, int targetX, int targetY, int targetZ,
                bool hasBreakingTarget, int breakingX, int breakingY, int breakingZ,
                int breakingStage, bool showEntityHitboxes);
    void shutdown();
    // True while a background mesh build is in progress for the current snapshot
    bool isMeshPending() const;
    // Port of Java GameRenderer.updateWorldIcon: captures the just-rendered
    // world framebuffer, center-crops to a square, resizes to 64x64 and writes
    // it as a PNG to iconPath (the world's icon.png). Call right after render().
    bool captureWorldIcon(const std::filesystem::path& iconPath);

private:
    std::unique_ptr<WorldRenderer> worldRenderer_;
};

}
