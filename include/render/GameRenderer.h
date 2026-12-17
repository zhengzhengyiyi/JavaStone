#pragma once

#include "network/Packets.h"
#include "entity/PassiveAnimalEntity.h"
#include "render/Camera.h"
#include "render/EnvironmentState.h"
#include "render/ItemEntityRenderer.h"
#include "render/ExplosionRenderer.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <utility>
#include <vector>

namespace inventory {
class PlayerInventory;
}

namespace Render {

class WorldRenderer;
struct RemotePlayerView;

// Inputs for buildSelfView — gathered by the client, assembled here.
struct SelfViewInput {
    double x = 0.0, y = 0.0, z = 0.0;
    float yaw = 0.0f, pitch = 0.0f;
    bool sneaking = false;
    bool fallFlying = false;
    float limbAngle = 0.0f, limbDistance = 0.0f;
    float hurtFlash = 0.0f;
    double velX = 0.0, velY = 0.0, velZ = 0.0;
    const inventory::PlayerInventory* inventory = nullptr;
};

class GameRenderer {
public:
    GameRenderer();
    ~GameRenderer();

    void initialize(const std::filesystem::path& assetRoot = "assets");
    void markChunkDirty(int chunkX, int chunkZ);
    void refreshAllChunks();
    void setMipmaps(int levels);
    void setExplosionParticles(std::vector<ExplosionParticleView> particles);
    void setFireOverlay(bool active);
    void setDragonDeathBeams(bool active, double x, double y, double z,
                             float progress);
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

    // Third-person camera offset (Java GameRenderer.transformCamera):
    // perspective 0 = first person, 1 = third person, 2 = front view.
    struct CameraPlacement {
        double x = 0.0, y = 0.0, z = 0.0;
        float yaw = 0.0f, pitch = 0.0f;
    };
    static CameraPlacement computeCamera(double x, double y, double z,
                                         float yaw, float pitch, int perspective);

    // Java EnderDragonDeathFeatureRenderer feed: finds the corpse among
    // the rendered animals and derives beam anchor + progress (ticks/200).
    // entityId <= 0 disables the beams.
    void updateDragonDeathBeams(
        const std::vector<std::shared_ptr<entity::PassiveAnimalEntity>>& animals,
        std::int32_t entityId, int ticks);

    // Third-person self view (Java renders the local player through the
    // same PlayerRenderer path): armor, held items, elytra, hurt flash.
    RemotePlayerView buildSelfView(const SelfViewInput& input) const;

    // Port of Java GameRenderer.updateWorldIcon: captures the just-rendered
    // world framebuffer, center-crops to a square, resizes to 64x64 and writes
    // it as a PNG to iconPath (the world's icon.png). Call right after render().
    // Owns the Java gating too: 1s throttle, icon.png existence, >10 loaded
    // chunks, no pending mesh. Returns true when a new icon was written.
    bool updateWorldIcon(
        const std::shared_ptr<const network::WorldSnapshot>& snapshot,
        const std::filesystem::path& iconPath);

    // World->screen projection for nametags, using the view-projection the
    // last render() call used (camera-relative input like WorldRenderer).
    bool projectToScreen(double worldX, double worldY, double worldZ,
                         double& screenX, double& screenY) const;

private:
    bool captureWorldIcon(const std::filesystem::path& iconPath);

    std::unique_ptr<WorldRenderer> worldRenderer_;
    // View-projection + camera origin captured during render() for
    // projectToScreen (nametags). Matrix has no translation — callers pass
    // camera-relative coordinates.
    Camera::Matrix4 viewProjection_{};
    double projCamX_ = 0.0, projCamY_ = 0.0, projCamZ_ = 0.0;
    int projWidth_ = 0, projHeight_ = 0;
    bool hasViewProjection_ = false;
    std::chrono::steady_clock::time_point lastWorldIconUpdate_{};
};

}
