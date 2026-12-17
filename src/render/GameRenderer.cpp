#include "render/GameRenderer.h"
#include "render/WorldRenderer.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"
#include "inventory/PlayerInventory.h"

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

void GameRenderer::setFireOverlay(bool active) {
    if (worldRenderer_) worldRenderer_->setFireOverlay(active);
}

void GameRenderer::setDragonDeathBeams(bool active, double x, double y, double z,
                                       float progress) {
    if (worldRenderer_)
        worldRenderer_->setDragonDeathBeams(active, x, y, z, progress);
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
    // Keep the view-projection for projectToScreen (nametags). Same matrix
    // WorldRenderer uses: eye position is camera + eye height.
    viewProjection_ = Camera::makeViewProjection(
        static_cast<float>(width) / static_cast<float>(height),
        cameraX, cameraY + cameraEyeHeight, cameraZ,
        cameraYaw, cameraPitch, static_cast<float>(fieldOfView));
    projCamX_ = cameraX;
    projCamY_ = cameraY + cameraEyeHeight;
    projCamZ_ = cameraZ;
    projWidth_ = width;
    projHeight_ = height;
    hasViewProjection_ = true;
}

void GameRenderer::shutdown() {
    if (worldRenderer_) worldRenderer_->shutdown();
    worldRenderer_.reset();
}

GameRenderer::CameraPlacement GameRenderer::computeCamera(
    double x, double y, double z, float yaw, float pitch, int perspective) {
    // Java GameRenderer.transformCamera / updateCamera: third-person modes
    // pull the camera back along the view direction.
    CameraPlacement cam;
    cam.x = x; cam.y = y; cam.z = z;
    cam.yaw = yaw; cam.pitch = pitch;
    if (perspective != 0) {
        const double thirdPersonDistance = 4.0;
        if (perspective == 2) {
            cam.yaw += 180.0f;
            cam.pitch = -cam.pitch;
        }
        const double yawRadians = cam.yaw * (M_PI / 180.0);
        const double pitchRadians = cam.pitch * (M_PI / 180.0);
        const double horizontalScale = std::cos(pitchRadians);
        const double forwardX = -std::sin(yawRadians) * horizontalScale;
        const double forwardY = -std::sin(pitchRadians);
        const double forwardZ = std::cos(yawRadians) * horizontalScale;
        cam.x -= forwardX * thirdPersonDistance;
        cam.y -= forwardY * thirdPersonDistance;
        cam.z -= forwardZ * thirdPersonDistance;
    }
    return cam;
}

void GameRenderer::updateDragonDeathBeams(
    const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals,
    std::int32_t entityId, int ticks) {
    // Java EnderDragonDeathFeatureRenderer: beams while the corpse animates
    // (deathTime 0-200), anchored at the dragon's body.
    bool beams = false;
    double bx = 0, by = 0, bz = 0;
    float progress = 0.0f;
    if (entityId > 0) {
        const auto corpse = std::find_if(animals.begin(), animals.end(),
            [&](const auto& a) { return a && a->getId() == entityId; });
        if (corpse != animals.end() && *corpse) {
            beams = true;
            bx = (*corpse)->getX();
            by = (*corpse)->getY() + 1.0;   // body center-ish
            bz = (*corpse)->getZ();
            progress = std::min(1.0f,
                static_cast<float>(ticks) / 200.0f);
        }
    }
    if (worldRenderer_)
        worldRenderer_->setDragonDeathBeams(beams, bx, by, bz, progress);
}

RemotePlayerView GameRenderer::buildSelfView(const SelfViewInput& input) const {
    RemotePlayerView view;
    view.hurtFlash = input.hurtFlash;
    view.velY = static_cast<float>(input.velY);
    view.velMag = static_cast<float>(std::sqrt(
        input.velX * input.velX + input.velY * input.velY + input.velZ * input.velZ));
    if (!input.inventory) return view;
    view.x = input.x;
    view.y = input.y;
    view.z = input.z;
    view.yaw = input.yaw;
    view.pitch = input.pitch;
    view.headYaw = input.yaw;
    view.sneaking = input.sneaking;
    view.fallFlying = input.fallFlying;
    {
        const auto& chest = input.inventory->armor[1];
        if (!chest.isEmpty()) {
            if (const auto* def =
                    inventory::ItemRegistry::byId(chest.item))
                view.elytra =
                    def->identifier == "minecraft:elytra";
        }
    }
    view.limbAngle = input.limbAngle;
    view.limbDistance = input.limbDistance;
    // armor[] is head, chest, legs, feet -> Java EquipmentSlot
    // 5..2 -> view index javaSlot - 2 = 3 - i.
    for (int i = 0; i < inventory::PlayerInventory::ARMOR_SIZE; ++i) {
        const auto& stack = input.inventory->armor[i];
        if (stack.isEmpty()) continue;
        view.armor[3 - i] = resolveArmorPiece(stack.item, 5 - i, -1);
    }
    if (!input.inventory->getMainHandStack().isEmpty()) {
        view.mainHandItem = input.inventory->getMainHandStack().item;
    }
    if (!input.inventory->offHand[0].isEmpty()) {
        view.offHandItem = input.inventory->offHand[0].item;
    }
    return view;
}

bool GameRenderer::updateWorldIcon(
    const std::shared_ptr<const network::WorldSnapshot>& snapshot,
    const std::filesystem::path& iconPath) {
    // Java GameRenderer.updateWorldIcon gating: once per second max, stop
    // when icon.png exists, need >10 loaded chunks and a finished mesh.
    if (iconPath.empty()) return false;
    const auto now = std::chrono::steady_clock::now();
    if (now - lastWorldIconUpdate_ < std::chrono::milliseconds(1000))
        return false;
    lastWorldIconUpdate_ = now;
    if (std::filesystem::is_regular_file(iconPath)) return false;
    if (!snapshot) return false;
    int loadedChunks = 0;
    for (const std::uint8_t loaded : snapshot->loadedChunks) {
        if (loaded) ++loadedChunks;
    }
    if (loadedChunks <= 10) return false;
    if (isMeshPending()) return false;
    return captureWorldIcon(iconPath);
}

bool GameRenderer::projectToScreen(double worldX, double worldY, double worldZ,
                                   double& screenX, double& screenY) const {
    if (!hasViewProjection_ || projWidth_ <= 0 || projHeight_ <= 0)
        return false;
    // Camera-relative: the stored matrix has no translation.
    const double px = worldX - projCamX_;
    const double py = worldY - projCamY_;
    const double pz = worldZ - projCamZ_;
    const auto& m = viewProjection_;
    const double cx = m[0] * px + m[4] * py + m[8] * pz + m[12];
    const double cy = m[1] * px + m[5] * py + m[9] * pz + m[13];
    const double cw = m[3] * px + m[7] * py + m[11] * pz + m[15];
    if (cw <= 0.01) return false; // behind the camera
    const double ndcX = cx / cw;
    const double ndcY = cy / cw;
    screenX = (ndcX + 1.0) * 0.5 * projWidth_;
    screenY = (1.0 - ndcY) * 0.5 * projHeight_;
    return true;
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
