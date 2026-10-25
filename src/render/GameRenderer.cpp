#include "render/GameRenderer.h"
#include "render/BlockRenderer.h"
#include <utility>

namespace Render {

GameRenderer::GameRenderer() {}
GameRenderer::~GameRenderer() {}

void GameRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (!blockRenderer_) blockRenderer_ = std::make_unique<BlockRenderer>();
    blockRenderer_->initialize(assetRoot);
}

void GameRenderer::render(std::shared_ptr<const network::WorldSnapshot> world, int width, int height,
                          double playerX, double playerY, double playerZ, float yaw, float pitch) {
    if (blockRenderer_)
        blockRenderer_->render(std::move(world), width, height, playerX, playerY, playerZ, yaw, pitch);
}

void GameRenderer::shutdown() {
    if (blockRenderer_) blockRenderer_->shutdown();
    blockRenderer_.reset();
}

bool GameRenderer::isMeshPending() const {
    return blockRenderer_ && blockRenderer_->isMeshPending();
}

} // namespace Render
