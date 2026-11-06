#include "render/GameRenderer.h"
#include "render/WorldRenderer.h"
#include <utility>

namespace Render {

GameRenderer::GameRenderer() {}
GameRenderer::~GameRenderer() {}

void GameRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (!worldRenderer_) worldRenderer_ = std::make_unique<WorldRenderer>();
    worldRenderer_->initialize(assetRoot);
}

void GameRenderer::markChunkDirty(int chunkX, int chunkZ) {
    if (worldRenderer_) worldRenderer_->markChunkDirty(chunkX, chunkZ);
}

void GameRenderer::render(std::shared_ptr<const network::WorldSnapshot> world, int width, int height,
                          double cameraX, double cameraY, double cameraZ, float cameraYaw, float cameraPitch,
                          float fieldOfView,
                          double cameraEyeHeight,
                          double playerX, double playerY, double playerZ, float playerYaw,
                          float limbAngle, float limbDistance, bool renderPlayer, bool playerSneaking,
                          bool renderHand, int mainHandItem, int offHandItem, float handSwing,
                          const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals,
                          bool hasBlockTarget, int targetX, int targetY, int targetZ,
                          bool hasBreakingTarget, int breakingX, int breakingY, int breakingZ,
                          int breakingStage) {
    if (worldRenderer_)
        worldRenderer_->render(std::move(world), width, height,
                               cameraX, cameraY, cameraZ, cameraEyeHeight, cameraYaw, cameraPitch, fieldOfView,
                               playerX, playerY, playerZ, playerYaw,
                               limbAngle, limbDistance, renderPlayer, playerSneaking, renderHand,
                               mainHandItem, offHandItem, handSwing,
                               animals,
                               hasBlockTarget, targetX, targetY, targetZ,
                               hasBreakingTarget, breakingX, breakingY, breakingZ, breakingStage);
}

void GameRenderer::shutdown() {
    if (worldRenderer_) worldRenderer_->shutdown();
    worldRenderer_.reset();
}

bool GameRenderer::isMeshPending() const {
    return worldRenderer_ && worldRenderer_->isMeshPending();
}

} // namespace Render
