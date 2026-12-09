#pragma once

#include "inventory/ItemStack.h"
#include "render/ExplosionRenderer.h"

#include <chrono>
#include <cstdint>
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
    std::vector<ExplosionParticleFx> explosionParticles_;
    std::vector<OrbView> experienceOrbs_;
    std::vector<FireworkRocketFx> fireworkRockets_;
    std::chrono::steady_clock::time_point lastFxTime_{};
    std::mt19937 rng_{std::random_device{}()};
    std::optional<DragonDeath> dragonDeath_;
};

} // namespace Client
