#pragma once

#include "inventory/ItemStack.h"
#include "render/ExplosionRenderer.h"

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <random>
#include <unordered_set>
#include <vector>

namespace Render {
class GameRenderer;
}

namespace Client {

/**
 * Client-side visual effects extracted from InGameScreen: explosion /
 * totem / firework particles, experience-orb billboards, and the ender
 * dragon death state. Owns all per-frame FX state so InGameScreen only
 * forwards spawn/update events.
 */
class ClientFx {
public:
    // Java ExperienceOrbEntity: server-authoritative position, client-side
    // age drives the green pulse. Ids live in the dedicated 1.5e9 range.
    struct OrbView {
        std::int32_t id = 0;
        double x = 0.0, y = 0.0, z = 0.0;
        int xpValue = 0;
        float ageSec = 0.0f;   // seconds since spawn (renderTicks = *20)
    };

    // Java EnderDragonEntity.field_7031 client-side: set by entity status
    // 201 (death start), advanced by tickDragonDeath; feeds the death
    // beams renderer and the 180-200 explosion particle window.
    struct DragonDeath {
        std::int32_t entityId = 0;
        int ticks = 0;
    };

    // Burst/spark/smoke particle record (see .cpp for kind meanings).
    struct ExplosionParticleFx {
        double x = 0.0, y = 0.0, z = 0.0;
        double vx = 0.0, vy = 0.0, vz = 0.0;
        float age = 0.0f;
        float life = 1.0f;
        float size0 = 0.5f, size1 = 1.0f;
        int kind = 0; // 0 = blast, 1 = smoke, 2 = totem spark, 4 = flash
        int color = -1; // packed 0xRRGGBB tint override (-1 = kind default)
    };

    // Client-side firework rocket (Java FireworkEntity launched by
    // useOnBlock): rises on accelerating Y velocity for lifeTime ticks,
    // trailing sparks, then bursts with its explosion payload.
    struct FireworkRocketFx {
        double x = 0.0, y = 0.0, z = 0.0;
        double vx = 0.0, vy = 0.0, vz = 0.0;
        int ticksLeft = 0;
        int trailTicks = 0;
        std::vector<inventory::FireworkExplosion> explosions;
    };

    void spawnExplosionParticles(double x, double y, double z, float radius);

    // Asset root (the directory containing "minecraft/") used to resolve
    // particle sprite lists from minecraft/particles/<type>.json — the
    // same data vanilla's ParticleManager.loadTextureList consumes.
    void setAssetRoot(std::filesystem::path assetRoot) {
        assetRoot_ = std::move(assetRoot);
    }

    // ---- Java ParticleS2CPacket / WorldEventS2CPacket -----------------
    // Type-specific parameter payload decoded from the packet (matches
    // net.minecraft.particle.*Effect.write order).
    struct ParticleParams {
        std::int32_t blockStateId = -1; // types 3 block / 23 falling_dust
        float dustR = 1.0f, dustG = 1.0f, dustB = 1.0f;
        float dustScale = 1.0f;         // type 14 dust
        std::int32_t itemId = -1;       // type 32 item
        std::int32_t itemCount = 1;
    };

    // Spawns `count` particles of a vanilla ParticleTypes registry id at
    // (x,y,z) with the packet's offset box + speed (Java
    // ParticleManager.addParticle semantics).
    void spawnParticlePacket(std::int32_t particleType, bool longDistance,
                             double x, double y, double z,
                             float offsetX, float offsetY, float offsetZ,
                             float speed, int count,
                             const ParticleParams& params);
    // Java WorldEventS2CPacket: 2001 = block-break crack burst.
    void spawnWorldEvent(std::int32_t eventId, std::int32_t x, std::int32_t y,
                         std::int32_t z, std::int32_t data, bool global);

    void spawnTotemParticles(double x, double y, double z);
    void spawnFireworkTrail(double x, double y, double z,
                            double vx, double vy, double vz);
    void spawnFireworkBurst(
        double x, double y, double z,
        const std::vector<inventory::FireworkExplosion>& explosions);
    void spawnFireworkRocketFx(double x, double y, double z,
                               const inventory::ItemStack& stack);
    void updateFireworkRockets();
    // Integrates particles + orbs and pushes billboard views to the
    // renderer (pass nullptr to just age state without emitting).
    void updateExplosionParticles(Render::GameRenderer* renderer);

    // Java EXPLOSION_EMITTER (entity status 200 during dragon dying):
    // one blast at a random offset around the given anchor.
    void spawnEmitterBlast(double x, double y, double z);

    // Orb bookkeeping used by the packet-apply paths.
    bool moveOrb(std::int32_t id, double x, double y, double z);
    void upsertOrb(std::int32_t id, double x, double y, double z, int xpValue);
    void removeOrbs(const std::unordered_set<std::int32_t>& ids);

    void startDragonDeath(std::int32_t entityId);
    // Advances the death timer; clears it past the 400-tick bound.
    void tickDragonDeath();
    const DragonDeath* dragonDeath() const { return dragonDeath_ ? &*dragonDeath_ : nullptr; }

    // World unload / dimension change: drops particles, orbs, and the
    // dragon death state (firework rockets are left to burn out).
    void clearTransient();

private:
    // Generic ParticleS2CPacket particle. Texture is a base path plus an
    // optional numbered frame suffix ("generic" + 8 -> generic_0..7.png);
    // blockStateId/itemId >= 0 override the sprite with the block face /
    // item icon texture resolved at spawn time.
    struct GenericParticleFx {
        double x = 0.0, y = 0.0, z = 0.0;
        double vx = 0.0, vy = 0.0, vz = 0.0;
        float age = 0.0f;
        float life = 1.0f;
        float size0 = 0.2f, size1 = 0.2f;
        float r = 1.0f, g = 1.0f, b = 1.0f;
        std::int32_t typeId = 0;
        // Ordered sprite list (Java SpriteProvider); frame index follows
        // SpriteBillboardParticle.setSpriteForAge: age*(N-1)/maxAge.
        // Empty = invisible particle (still simulated, never rendered).
        std::shared_ptr<const std::vector<std::string>> texFrames;
        std::int32_t blockStateId = -1;
        int itemId = -1;
        float gravity = 0.0f;  // blocks/sec^2 downward accel
        float damp = 0.0f;     // exponential velocity damping /sec
        float spinPhase = 0.0f; // unused phase for future rotation
    };

    std::vector<GenericParticleFx> particles_;
    std::vector<ExplosionParticleFx> explosionParticles_;
    std::vector<OrbView> experienceOrbs_;
    std::vector<FireworkRocketFx> fireworkRockets_;
    std::chrono::steady_clock::time_point lastFxTime_{};
    std::mt19937 rng_{std::random_device{}()};
    std::optional<DragonDeath> dragonDeath_;
    std::filesystem::path assetRoot_;
};

} // namespace Client
