#pragma once

#include "network/Packets.h"
#include "render/EnvironmentState.h"
#include "render/PlayerEntityRenderer.h"
#include "render/PassiveAnimalRenderer.h"
#include "render/ItemEntityRenderer.h"
#include "render/ItemFrameRenderer.h"
#include "render/EnchantBookRenderer.h"
#include "render/ExplosionRenderer.h"
#include "render/FireOverlayRenderer.h"
#include "render/DragonBeamRenderer.h"
#include "entity/PassiveAnimalEntity.h"

#include <array>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace Render {

class BlockRenderer;

// Remote-player view state (Java PlayerSpawn + movement packets).
// name/skinTexture come from the PlayerList packet; skinTexture is an
// absolute path to a downloaded skin PNG (empty -> default steve skin).
struct RemotePlayerView {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    float yaw = 0.0f;
    float pitch = 0.0f;
    // Java LivingEntity.headYaw: absolute look-direction yaw; the head box
    // rotates by (headYaw - yaw) relative to the body.
    float headYaw = 0.0f;
    bool sneaking = false;
    // Java EntityPose.FALL_FLYING: prone elytra-glide pose. Only the local
    // player's flag is known client-side (remote flag sync is not wired).
    bool fallFlying = false;
    // Java ElytraFeatureRenderer: chest slot holds an elytra — renders the
    // wing model on the back regardless of gliding state.
    bool elytra = false;
    float limbAngle = 0.0f;
    float limbDistance = 0.0f;
    std::string name;
    std::string skinTexture;
    // Equipped armor pieces (index = javaSlot - 2: feet, legs, chest, head).
    std::array<ArmorPieceView, 4> armor{};
    // Held items: internal item ids, 0 = empty (Java EquipmentSlot 0/1).
    int mainHandItem = 0;
    int offHandItem = 0;
    // Java LivingEntityRenderer hurt overlay: 1.0 while hurtTime > 0.
    float hurtFlash = 0.0f;
    // Velocity for the elytra pitch blend (Java ElytraEntityModel:
    // p = 1 - pow(-vel.y/|vel|, 1.5) while diving). Remote players have
    // no velocity sync — velMag 0 falls back to the full glide pose.
    float velY = 0.0f;
    float velMag = 0.0f;
};

class WorldRenderer {
public:
    WorldRenderer();
    ~WorldRenderer();

    void initialize(const std::filesystem::path& assetRoot);
    void markChunkDirty(int chunkX, int chunkZ);
    void refreshAllChunks();
    void setMipmaps(int levels);
    // Transient explosion particles for this frame (set by the screen
    // before render; cleared after use).
    void setExplosionParticles(std::vector<ExplosionParticleView> particles) {
        explosionParticles_ = std::move(particles);
    }
    // Java InGameOverlayRenderer.renderFireOverlay: two view-space flame
    // quads shown while the local player isOnFire (fireTicks > 0),
    // first-person only, never for spectators.
    void setFireOverlay(bool active) { fireOverlay_ = active; }
    // Ender dragon death beams (Java EnderDragonDeathFeatureRenderer):
    // active while the corpse animates; origin = dragon body center,
    // progress = deathTime / 200.
    void setDragonDeathBeams(bool active, double x, double y, double z,
                             float progress) {
        dragonBeamsActive_ = active;
        beamX_ = x; beamY_ = y; beamZ_ = z; beamProgress_ = progress;
    }
    void render(std::shared_ptr<const network::WorldSnapshot> world, int width, int height,
                const Render::RenderEnvironment& renderEnv,
                double cameraX, double cameraY, double cameraZ, double cameraEyeHeight,
                float cameraYaw, float cameraPitch, float fieldOfView,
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
    bool isMeshPending() const;

private:
    std::unique_ptr<BlockRenderer> blockRenderer_;
    // Java WorldRenderer.renderSky/renderClouds/renderWeather: celestial
    // bodies, cloud sheet and precipitation streaks. Owned here, borrowed
    // by BlockRenderer for the post-dome sky pass.
    std::unique_ptr<class SkyRenderer> skyRenderer_;
    std::unique_ptr<class ShaderProgram> selectionProgram_;
    PlayerEntityRenderer playerRenderer_;
    PassiveAnimalRenderer passiveAnimalRenderer_;
    ItemEntityRenderer itemEntityRenderer_;
    ItemFrameRenderer itemFrameRenderer_;
    EnchantBookRenderer enchantBookRenderer_;
    ExplosionRenderer explosionRenderer_;
    FireOverlayRenderer fireOverlayRenderer_;
    DragonBeamRenderer dragonBeamRenderer_;
    std::vector<ExplosionParticleView> explosionParticles_;
    bool fireOverlay_ = false;
    bool dragonBeamsActive_ = false;
    double beamX_ = 0.0, beamY_ = 0.0, beamZ_ = 0.0;
    float beamProgress_ = 0.0f;
    unsigned int selectionVertexArray_ = 0;
    unsigned int selectionVertexBuffer_ = 0;
    bool initialized_ = false;
};

}