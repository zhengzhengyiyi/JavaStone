#include "render/GameRenderer.h"
#include "render/WorldRenderer.h"

#if defined(__APPLE__)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>
#else
#include <GL/glew.h>
#endif

#include <png.h>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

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

void GameRenderer::refreshAllChunks() {
    if (worldRenderer_) worldRenderer_->refreshAllChunks();
}

void GameRenderer::setMipmaps(int levels) {
    if (worldRenderer_) worldRenderer_->setMipmaps(levels);
}

void GameRenderer::setExplosionParticles(std::vector<ExplosionParticleView> particles) {
    if (worldRenderer_) worldRenderer_->setExplosionParticles(std::move(particles));
}

void GameRenderer::render(std::shared_ptr<const network::WorldSnapshot> world, int width, int height,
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
                          int breakingStage, bool showEntityHitboxes) {
    if (worldRenderer_)
        worldRenderer_->render(std::move(world), width, height, renderEnv,
                               cameraX, cameraY, cameraZ, cameraEyeHeight, cameraYaw, cameraPitch, fieldOfView,
                               playerX, playerY, playerZ, playerYaw,
                               limbAngle, limbDistance, renderPlayer, playerSneaking, renderHand,
                               mainHandItem, offHandItem, handSwing,
                               animals, droppedItems, remotePlayers, selfView,
                               hasBlockTarget, targetX, targetY, targetZ,
                               hasBreakingTarget, breakingX, breakingY, breakingZ, breakingStage,
                               showEntityHitboxes);
}

void GameRenderer::shutdown() {
    if (worldRenderer_) worldRenderer_->shutdown();
    worldRenderer_.reset();
}

bool GameRenderer::isMeshPending() const {
    return worldRenderer_ && worldRenderer_->isMeshPending();
}

bool GameRenderer::captureWorldIcon(const std::filesystem::path& iconPath) {
    // Port of Java GameRenderer.updateWorldIcon: center-crop the framebuffer
    // to a square, resize to 64x64 and write it as a PNG.
    GLint viewport[4] = {0, 0, 0, 0};
    glGetIntegerv(GL_VIEWPORT, viewport);
    const int fbW = viewport[2];
    const int fbH = viewport[3];
    if (fbW <= 0 || fbH <= 0) return false;

    std::vector<unsigned char> pixels(static_cast<std::size_t>(fbW) * fbH * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, fbW, fbH, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    // glReadPixels rows are bottom-up; cropY/cropX are in that space.
    const int side = std::min(fbW, fbH);
    const int cropX = (fbW - side) / 2;
    const int cropY = (fbH - side) / 2;
    constexpr int outSize = 64;
    std::vector<unsigned char> out(static_cast<std::size_t>(outSize) * outSize * 4);

    for (int dy = 0; dy < outSize; ++dy) {
        const int sy0 = cropY + static_cast<int>(dy * side / static_cast<double>(outSize));
        const int sy1 = cropY + static_cast<int>((dy + 1) * side / static_cast<double>(outSize));
        for (int dx = 0; dx < outSize; ++dx) {
            const int sx0 = cropX + static_cast<int>(dx * side / static_cast<double>(outSize));
            const int sx1 = cropX + static_cast<int>((dx + 1) * side / static_cast<double>(outSize));
            double r = 0.0, g = 0.0, b = 0.0, a = 0.0;
            std::uint64_t count = 0;
            for (int sy = sy0; sy < sy1; ++sy) {
                for (int sx = sx0; sx < sx1; ++sx) {
                    const std::size_t offset =
                        (static_cast<std::size_t>(sy) * fbW + sx) * 4;
                    r += pixels[offset];
                    g += pixels[offset + 1];
                    b += pixels[offset + 2];
                    a += pixels[offset + 3];
                    ++count;
                }
            }
            if (count == 0) continue;
            // PNG rows are top-down; flip the bottom-up crop row.
            const std::size_t dst =
                (static_cast<std::size_t>(outSize - 1 - dy) * outSize + dx) * 4;
            out[dst]     = static_cast<unsigned char>(r / count);
            out[dst + 1] = static_cast<unsigned char>(g / count);
            out[dst + 2] = static_cast<unsigned char>(b / count);
            out[dst + 3] = static_cast<unsigned char>(a / count);
        }
    }

    png_image image{};
    image.version = PNG_IMAGE_VERSION;
    image.width = outSize;
    image.height = outSize;
    image.format = PNG_FORMAT_RGBA;
    const bool ok = png_image_write_to_file(
        &image, iconPath.string().c_str(), 0, out.data(),
        static_cast<png_int_32>(outSize * 4), nullptr) != 0;
    png_image_free(&image);
    return ok;
}

} // namespace Render
