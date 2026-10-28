#include "render/WorldRenderer.h"

#include "render/BlockRenderer.h"
#include "render/Camera.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <utility>

namespace Render {

WorldRenderer::WorldRenderer() = default;
WorldRenderer::~WorldRenderer() { shutdown(); }

void WorldRenderer::initialize(const std::filesystem::path& assetRoot) {
    if (initialized_) return;
    blockRenderer_ = std::make_unique<BlockRenderer>();
    blockRenderer_->initialize(assetRoot);
    playerRenderer_.initialize(assetRoot);
    initialized_ = true;
}

void WorldRenderer::render(std::shared_ptr<const network::WorldSnapshot> world,
                           int width, int height,
                           double cameraX, double cameraY, double cameraZ, double cameraEyeHeight,
                           float cameraYaw, float cameraPitch,
                           double playerX, double playerY, double playerZ, float playerYaw,
                           float limbAngle, float limbDistance,
                           bool renderPlayer) {
    if (!initialized_ || width <= 0 || height <= 0) return;
    const Camera::Matrix4 viewProjection = Camera::makeViewProjection(
        static_cast<float>(width) / height,
        cameraX, cameraY + cameraEyeHeight, cameraZ, cameraYaw, cameraPitch);
    blockRenderer_->render(world, width, height, cameraPitch, viewProjection);
    if (renderPlayer) {
        glEnable(GL_DEPTH_TEST);
        glDepthFunc(GL_LEQUAL);
        playerRenderer_.render(viewProjection, playerX, playerY, playerZ, playerYaw,
                               limbAngle, limbDistance);
        glDisable(GL_DEPTH_TEST);
    }
}

void WorldRenderer::shutdown() {
    playerRenderer_.shutdown();
    if (blockRenderer_) blockRenderer_->shutdown();
    blockRenderer_.reset();
    initialized_ = false;
}

bool WorldRenderer::isMeshPending() const {
    return blockRenderer_ && blockRenderer_->isMeshPending();
}

}