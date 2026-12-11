#include "client/ClientFx.h"

#include "block/Blocks.h"
#include "inventory/ItemRegistry.h"
#include "render/BlockModelResolver.h"
#include "render/GameRenderer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <random>

namespace Client {

void ClientFx::spawnExplosionParticles(double x, double y, double z,
                                       float radius) {
    // Java ExplosionParticleManager: a burst of fireball particles plus
    // slower-rising smoke, scattered through the blast sphere.
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const float power = std::max(1.0f, radius);
    const int blastCount = static_cast<int>(power * power * 1.6f);
    const int smokeCount = static_cast<int>(power * power * 0.8f);
    auto spawn = [&](int kind, int count, float spread, float speed,
                     float lifeMin, float lifeMax, float sizeScale) {
        for (int i = 0; i < count; ++i) {
            ExplosionParticleFx p;
            p.kind = kind;
            // Random point in a sphere of `spread` blocks.
            const float theta = unit(rng_) * 6.2831853f;
            const float phi = std::acos(2.0f * unit(rng_) - 1.0f);
            const float r = spread * std::cbrt(unit(rng_));
            p.x = x + r * std::sin(phi) * std::cos(theta);
            p.y = y + r * std::cos(phi);
            p.z = z + r * std::sin(phi) * std::sin(theta);
            const float vx = std::sin(phi) * std::cos(theta);
            const float vy = std::cos(phi);
            const float vz = std::sin(phi) * std::sin(theta);
            const float s = speed * (0.4f + unit(rng_));
            p.vx = vx * s;
            p.vy = vy * s + (kind == 1 ? 0.8f : 0.4f) * unit(rng_);
            p.vz = vz * s;
            p.life = lifeMin + unit(rng_) * (lifeMax - lifeMin);
            const float base = sizeScale * (0.6f + 0.8f * unit(rng_));
            if (kind == 0) {
                p.size0 = base * 0.6f;
                p.size1 = base * 2.2f;
            } else {
                p.size0 = base;
                p.size1 = base * 3.0f;
            }
            explosionParticles_.push_back(p);
        }
    };
    spawn(0, blastCount, power * 0.7f, 3.0f, 0.25f, 0.45f, power * 0.35f);
    spawn(1, smokeCount, power * 0.6f, 1.4f, 0.8f, 1.6f, power * 0.3f);
}

void ClientFx::spawnTotemParticles(double x, double y, double z) {
    // Java LivingEntity.handleStatus(35): ~35 ITEM_TOTEM sparkles scattered
    // around the entity, drifting outward and fading fast.
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    for (int i = 0; i < 35; ++i) {
        ExplosionParticleFx p;
        p.kind = 2;
        p.x = x + (unit(rng_) - 0.5f) * 0.8f;
        p.y = y + (unit(rng_) - 0.5f) * 1.2f;
        p.z = z + (unit(rng_) - 0.5f) * 0.8f;
        p.vx = (unit(rng_) - 0.5f) * 1.6f;
        p.vy = unit(rng_) * 1.2f;
        p.vz = (unit(rng_) - 0.5f) * 1.6f;
        p.life = 0.4f + unit(rng_) * 0.4f;
        const float base = 0.08f + unit(rng_) * 0.1f;
        p.size0 = base;
        p.size1 = base * 0.4f;
        explosionParticles_.push_back(p);
    }
}

void ClientFx::spawnFireworkTrail(double x, double y, double z,
                                  double vx, double vy, double vz) {
    // Java FireworkEntity tick: every second tick a FIREWORK particle
    // trails the rocket — small white spark inheriting ~half its fall speed.
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    ExplosionParticleFx p;
    p.kind = 2;
    p.x = x + (unit(rng_) - 0.5f) * 0.1f;
    p.y = y + (unit(rng_) - 0.5f) * 0.1f;
    p.z = z + (unit(rng_) - 0.5f) * 0.1f;
    p.vx = vx * 0.2 + (unit(rng_) - 0.5f) * 0.1f;
    p.vy = -vy * 0.5 + (unit(rng_) - 0.5f) * 0.1f;
    p.vz = vz * 0.2 + (unit(rng_) - 0.5f) * 0.1f;
    p.life = 0.25f + unit(rng_) * 0.25f;
    const float base = 0.05f + unit(rng_) * 0.06f;
    p.size0 = base;
    p.size1 = base * 0.5f;
    p.color = 0xFFF6D8; // warm white spark
    explosionParticles_.push_back(p);
}

void ClientFx::spawnFireworkBurst(
    double x, double y, double z,
    const std::vector<inventory::FireworkExplosion>& explosions) {
    // Java FireworkEntity.handleStatus(17) -> addFireworkParticle: one
    // FireworksSparkParticle swarm per explosion compound, tinted by its
    // Colors list. No explosions -> a few POOF puffs instead.
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    if (explosions.empty()) {
        for (int i = 0; i < 4; ++i) {
            ExplosionParticleFx p;
            p.kind = 1;
            p.x = x + (unit(rng_) - 0.5f) * 0.4f;
            p.y = y + (unit(rng_) - 0.5f) * 0.4f;
            p.z = z + (unit(rng_) - 0.5f) * 0.4f;
            p.vx = (unit(rng_) - 0.5f) * 0.3f;
            p.vy = unit(rng_) * 0.3f;
            p.vz = (unit(rng_) - 0.5f) * 0.3f;
            p.life = 0.4f + unit(rng_) * 0.4f;
            p.size0 = 0.25f;
            p.size1 = 0.6f;
            explosionParticles_.push_back(p);
        }
        return;
    }
    auto randomDir = [&]() {
        const float theta = unit(rng_) * 6.2831853f;
        const float phi = std::acos(2.0f * unit(rng_) - 1.0f);
        return std::array<double, 3>{
            std::sin(phi) * std::cos(theta), std::cos(phi),
            std::sin(phi) * std::sin(theta)};
    };
    for (const auto& e : explosions) {
        // Java FireworksSparkParticle: ~50-160 sparks per explosion,
        // scaled by color count and burst type.
        int count = 40 + static_cast<int>(e.colors.size()) * 15 +
                    e.type * 15 + (e.trail ? 15 : 0);
        count = std::min(count, 160);
        // Color pool: Colors (or FadeColors when fading with no Colors);
        // creeper bursts default to green like Java's type-3 render.
        std::vector<int> pool = e.colors;
        if (pool.empty()) pool = e.fadeColors;
        if (pool.empty() && e.type == 3) pool.push_back(0x55FF55);
        if (pool.empty()) pool.push_back(0xFFFFFF);
        const float speed = 1.8f + e.type * 0.35f;
        for (int i = 0; i < count; ++i) {
            ExplosionParticleFx p;
            p.kind = 2;
            p.x = x + (unit(rng_) - 0.5f) * 0.3f;
            p.y = y + (unit(rng_) - 0.5f) * 0.3f;
            p.z = z + (unit(rng_) - 0.5f) * 0.3f;
            const auto dir = randomDir();
            const float s = speed * (0.5f + unit(rng_) * 0.8f);
            p.vx = dir[0] * s;
            p.vy = dir[1] * s;
            p.vz = dir[2] * s;
            p.life = 0.5f + unit(rng_) * 0.9f;
            const float base = 0.06f + unit(rng_) * 0.09f;
            p.size0 = base;
            p.size1 = base * (0.4f + unit(rng_) * 0.5f);
            // Fading bursts mix FadeColors into the palette.
            if (e.fade && !e.fadeColors.empty() &&
                unit(rng_) < 0.35f) {
                p.color = e.fadeColors[
                    static_cast<std::size_t>(unit(rng_) *
                                             e.fadeColors.size()) %
                    e.fadeColors.size()];
            } else {
                p.color = pool[static_cast<std::size_t>(
                    unit(rng_) * pool.size()) % pool.size()];
            }
            explosionParticles_.push_back(p);
        }
        // Java flashes a bright core for bigger bursts.
        if (e.type >= 1 || e.colors.size() > 1) {
            ExplosionParticleFx flash;
            flash.kind = 4;
            flash.x = x; flash.y = y; flash.z = z;
            flash.life = 0.18f + unit(rng_) * 0.1f;
            flash.size0 = 0.8f + e.type * 0.3f;
            flash.size1 = 0.2f;
            flash.color = pool.front();
            explosionParticles_.push_back(flash);
        }
    }
}

void ClientFx::spawnFireworkRocketFx(double x, double y, double z,
                                     const inventory::ItemStack& stack) {
    // Java FireworkEntity launched by useOnBlock: small random launch
    // velocity, lifeTime = 10*(1+Flight) + rand(6) + rand(7) ticks.
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    std::normal_distribution<float> gauss(0.0f, 1.0f);
    std::uniform_int_distribution<int> dist6(0, 5);
    std::uniform_int_distribution<int> dist7(0, 6);
    FireworkRocketFx rocket;
    rocket.x = x; rocket.y = y; rocket.z = z;
    rocket.vx = gauss(rng_) * 0.001f;
    rocket.vy = 0.05;
    rocket.vz = gauss(rng_) * 0.001f;
    rocket.ticksLeft =
        10 * (1 + std::clamp(stack.fireworkFlight, 0, 3)) +
        dist6(rng_) + dist7(rng_);
    rocket.explosions = stack.fireworkExplosions;
    fireworkRockets_.push_back(std::move(rocket));
    spawnFireworkTrail(x, y, z, 0.0, 0.05, 0.0);
}

void ClientFx::updateFireworkRockets() {
    // Java FireworkEntity.tick (not shot by entity): velocity xz *= 1.15,
    // vy += 0.04 each tick; trail spark every second tick; burst + remove
    // when life exceeds lifeTime.
    for (auto it = fireworkRockets_.begin(); it != fireworkRockets_.end();) {
        auto& r = *it;
        r.vx *= 1.15;
        r.vz *= 1.15;
        r.vy += 0.04;
        r.x += r.vx * 0.05;
        r.y += r.vy * 0.05;
        r.z += r.vz * 0.05;
        if ((++r.trailTicks & 1) == 0)
            spawnFireworkTrail(r.x, r.y, r.z, r.vx, r.vy, r.vz);
        if (--r.ticksLeft <= 0) {
            spawnFireworkBurst(r.x, r.y, r.z, r.explosions);
            it = fireworkRockets_.erase(it);
        } else {
            ++it;
        }
    }
}

void ClientFx::updateExplosionParticles(Render::GameRenderer* renderer) {
    const auto now = std::chrono::steady_clock::now();
    const double dtSec = lastFxTime_.time_since_epoch().count() == 0
        ? 0.016
        : std::min(0.1, std::chrono::duration<double>(now - lastFxTime_).count());
    lastFxTime_ = now;
    std::vector<Render::ExplosionParticleView> views;
    views.reserve(explosionParticles_.size() + experienceOrbs_.size());
    explosionParticles_.erase(std::remove_if(explosionParticles_.begin(),
        explosionParticles_.end(), [&](ExplosionParticleFx& p) {
            p.age += static_cast<float>(dtSec);
            if (p.age >= p.life) return true;
            const float t = p.age / p.life;
            // Blast particles decelerate and fall; smoke drifts upward;
            // totem sparks decelerate hard and hang briefly.
            const double drag = p.kind == 0 ? 2.2 : p.kind == 2 ? 3.5 : 0.6;
            p.vx -= p.vx * drag * dtSec;
            p.vy -= p.vy * drag * dtSec;
            p.vz -= p.vz * drag * dtSec;
            if (p.kind == 0) p.vy -= 3.0 * dtSec;
            else if (p.kind == 1) p.vy += 0.6 * dtSec;
            p.x += p.vx * dtSec;
            p.y += p.vy * dtSec;
            p.z += p.vz * dtSec;
            Render::ExplosionParticleView view;
            view.x = p.x;
            view.y = p.y;
            view.z = p.z;
            view.size = p.size0 + (p.size1 - p.size0) * t;
            if (p.kind == 0) {
                // 8-frame blast sheet, warm tint, fast fade.
                const int frame = std::min(7, static_cast<int>(t * 8.0f));
                view.texture = "minecraft/textures/particle/explosion_" +
                               std::to_string(frame) + ".png";
                const float fade = 1.0f - t * t;
                view.r = 1.0f;
                view.g = 0.85f + 0.15f * (1.0f - t);
                view.b = 0.55f + 0.45f * (1.0f - t);
                view.a = fade;
            } else if (p.kind == 2) {
                // 8-frame spark sheet, golden totem tint, quick fade.
                const int frame = std::min(7, static_cast<int>(t * 8.0f));
                view.texture = "minecraft/textures/particle/spark_" +
                               std::to_string(frame) + ".png";
                view.r = 1.0f;
                view.g = 0.75f + 0.25f * (1.0f - t);
                view.b = 0.2f + 0.3f * (1.0f - t);
                view.a = 1.0f - t * t;
            } else if (p.kind == 4) {
                // Firework burst flash: single-frame flash.png, fast fade.
                view.texture = "minecraft/textures/particle/flash.png";
                view.r = view.g = view.b = 1.0f;
                view.a = 1.0f - t;
            } else {
                // 12-frame smoke sheet, gray, slow fade.
                const int frame = std::min(11, static_cast<int>(t * 12.0f));
                view.texture = "minecraft/textures/particle/big_smoke_" +
                               std::to_string(frame) + ".png";
                const float shade = 0.55f - 0.25f * t;
                view.r = view.g = view.b = shade;
                view.a = 0.6f * (1.0f - t);
            }
            // Firework sparks carry a packed 0xRRGGBB dye tint.
            if (p.color >= 0 && (p.kind == 2 || p.kind == 4)) {
                view.r = static_cast<float>((p.color >> 16) & 0xFF) / 255.0f;
                view.g = static_cast<float>((p.color >> 8) & 0xFF) / 255.0f;
                view.b = static_cast<float>(p.color & 0xFF) / 255.0f;
            }
            views.push_back(std::move(view));
            return false;
        }), explosionParticles_.end());
    // Java ExperienceOrbEntityRenderer: persistent billboard orbs riding
    // the same textured-particle channel. Sprite quadrant comes from the
    // orb's XP denomination; color is the sin-pulsing green tint.
    for (auto& orb : experienceOrbs_) {
        orb.ageSec += static_cast<float>(dtSec);
        if (orb.ageSec >= 300.0f) continue;   // Java orbAge >= 6000 ticks
        // getOrbSize: denomination -> 4x4 sprite index.
        int orbSize = 0;
        if (orb.xpValue >= 2477) orbSize = 10;
        else if (orb.xpValue >= 1237) orbSize = 9;
        else if (orb.xpValue >= 617) orbSize = 8;
        else if (orb.xpValue >= 307) orbSize = 7;
        else if (orb.xpValue >= 149) orbSize = 6;
        else if (orb.xpValue >= 73) orbSize = 5;
        else if (orb.xpValue >= 37) orbSize = 4;
        else if (orb.xpValue >= 17) orbSize = 3;
        else if (orb.xpValue >= 7) orbSize = 2;
        else if (orb.xpValue >= 3) orbSize = 1;
        const int col = orbSize % 4;
        const int row = orbSize / 4;
        Render::ExplosionParticleView view;
        view.x = orb.x;
        view.y = orb.y + 0.1;   // Java translatef(0, 0.1, 0)
        view.z = orb.z;
        view.size = 0.3f;       // Java quad edge 1.0 * scale 0.3
        view.texture = "minecraft/textures/entity/experience_orb.png";
        view.u0 = static_cast<float>(col * 16) / 64.0f;
        view.u1 = static_cast<float>(col * 16 + 16) / 64.0f;
        view.v0 = static_cast<float>(row * 16) / 64.0f;
        view.v1 = static_cast<float>(row * 16 + 16) / 64.0f;
        const float u = (orb.ageSec * 20.0f) * 0.5f;   // (renderTicks)/2
        const float green = (std::sin(u) + 1.0f) * 0.5f;
        const float blue = (std::sin(u + 4.1887903f) + 1.0f) * 0.1f;
        view.r = green;
        view.g = 1.0f;
        view.b = blue;
        view.a = 128.0f / 255.0f;
        views.push_back(std::move(view));
    }
    experienceOrbs_.erase(std::remove_if(experienceOrbs_.begin(),
        experienceOrbs_.end(),
        [](const OrbView& orb) { return orb.ageSec >= 300.0f; }),
        experienceOrbs_.end());
    // Generic ParticleS2CPacket particles: Java Particle.tick — gravity
    // accel, 0.98^tick drag, then position integration.
    particles_.erase(std::remove_if(particles_.begin(), particles_.end(),
        [&](GenericParticleFx& p) {
            p.age += static_cast<float>(dtSec);
            if (p.age >= p.life) return true;
            const float t = p.age / p.life;
            const double ticks = dtSec * 20.0;
            const double drag = std::pow(static_cast<double>(p.damp), ticks);
            p.vx *= drag;
            p.vy = p.vy * drag - p.gravity * dtSec;
            p.vz *= drag;
            p.x += p.vx * dtSec;
            p.y += p.vy * dtSec;
            p.z += p.vz * dtSec;
            Render::ExplosionParticleView view;
            view.x = p.x;
            view.y = p.y;
            view.z = p.z;
            view.size = p.size0 + (p.size1 - p.size0) * t;
            view.r = p.r;
            view.g = p.g;
            view.b = p.b;
            view.a = 1.0f - t;
            const int frame = p.frameCount > 1
                ? std::min(p.frameCount - 1,
                           static_cast<int>(t * p.frameCount))
                : 0;
            view.texture = p.frameCount > 1
                ? p.texBase + "_" + std::to_string(frame) + ".png"
                : (p.texBase.size() >= 4 &&
                   p.texBase.compare(p.texBase.size() - 4, 4, ".png") == 0
                       ? p.texBase
                       : p.texBase + ".png");
            views.push_back(std::move(view));
            return false;
        }), particles_.end());
    if (views.empty() && explosionParticles_.empty() && renderer)
        renderer->setExplosionParticles({});
    else if (renderer)
        renderer->setExplosionParticles(std::move(views));
}

void ClientFx::spawnEmitterBlast(double x, double y, double z) {
    // Java EXPLOSION_EMITTER (entity status 200 during dragon dying):
    // one blast at a random offset around the dragon's head.
    std::uniform_real_distribution<float> jx(-4.0f, 4.0f);
    std::uniform_real_distribution<float> jy(-2.0f, 2.0f);
    std::uniform_real_distribution<float> jz(-4.0f, 4.0f);
    ExplosionParticleFx p;
    p.kind = 0;
    p.x = x + jx(rng_);
    p.y = y + 2.0 + jy(rng_);
    p.z = z + jz(rng_);
    p.life = 0.55f;
    p.size0 = 0.4f;
    p.size1 = 2.2f;
    explosionParticles_.push_back(p);
}

bool ClientFx::moveOrb(std::int32_t id, double x, double y, double z) {
    const auto orb = std::find_if(experienceOrbs_.begin(),
        experienceOrbs_.end(),
        [&](const OrbView& o) { return o.id == id; });
    if (orb == experienceOrbs_.end()) return false;
    orb->x = x; orb->y = y; orb->z = z;
    return true;
}

void ClientFx::upsertOrb(std::int32_t id, double x, double y, double z,
                         int xpValue) {
    auto it = std::find_if(experienceOrbs_.begin(), experienceOrbs_.end(),
        [&](const OrbView& orb) { return orb.id == id; });
    if (it != experienceOrbs_.end()) {
        it->x = x; it->y = y; it->z = z;
        it->xpValue = xpValue;
        return;
    }
    experienceOrbs_.push_back({id, x, y, z, xpValue, 0.0f});
}

void ClientFx::removeOrbs(const std::unordered_set<std::int32_t>& ids) {
    experienceOrbs_.erase(std::remove_if(experienceOrbs_.begin(),
        experienceOrbs_.end(),
        [&](const OrbView& orb) { return ids.count(orb.id) != 0; }),
        experienceOrbs_.end());
}

void ClientFx::startDragonDeath(std::int32_t entityId) {
    dragonDeath_ = DragonDeath{entityId, 0};
}

void ClientFx::tickDragonDeath() {
    if (dragonDeath_ && ++dragonDeath_->ticks > 400)
        dragonDeath_.reset();
}

namespace {

// Vanilla ParticleTypes registry (net.minecraft.particle.ParticleTypes,
// 1.14.4 registration order). Texture bases omit the extension; frames>1
// selects "<base>_<frame>.png", frames==1 selects "<base>.png".
// accel = blocks/sec^2 downward acceleration (negative = buoyant/rising),
// damp = per-tick velocity retention factor (Java's 0.98 baseline).
struct ParticleTypeInfo {
    const char* base;
    int frames;
    float size0, size1;
    float lifeMin, lifeMax; // seconds
    float accel;
    float damp;
    float r, g, b;
};

#define P "minecraft/textures/particle/"

const ParticleTypeInfo kParticleTypes[] = {
    /* 0 ambient_entity_effect */ {P "generic", 8, .50f, .50f, 1.0f, 2.0f, 0.f, .90f, 1,1,1},
    /* 1 angry_villager        */ {P "angry", 1, .25f, .25f, .5f, 1.0f, 0.f, .90f, 1,1,1},
    /* 2 barrier (invisible)   */ {"", 1, 0.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0,0,0},
    /* 3 block                 */ {P "generic", 1, .20f, .20f, .30f, .80f, 8.f, .90f, .85f,.85f,.85f},
    /* 4 bubble                */ {P "bubble", 1, .10f, .10f, 1.0f, 2.0f, -6.f, .95f, 1,1,1},
    /* 5 cloud                 */ {P "generic", 8, .60f, .90f, 3.0f, 5.0f, -.5f, .80f, .95f,.95f,.95f},
    /* 6 crit                  */ {P "critical_hit", 1, .50f, .50f, .20f, .40f, 0.f, .70f, 1,1,1},
    /* 7 damage_indicator      */ {P "damage", 1, .50f, .50f, .30f, .50f, 0.f, .80f, 1,1,1},
    /* 8 dragon_breath         */ {P "generic", 8, .50f, .50f, 1.0f, 2.0f, -1.f, .85f, .60f,.30f,.90f},
    /* 9 dripping_lava         */ {P "drip_hang", 1, .15f, .15f, .50f, 1.0f, 4.f, .90f, 1,.45f,.10f},
    /* 10 falling_lava         */ {P "drip_fall", 1, .15f, .15f, .30f, .60f, 10.f, .90f, 1,.45f,.10f},
    /* 11 landing_lava         */ {P "drip_land", 1, .15f, .15f, .30f, .60f, 8.f, .90f, 1,.45f,.10f},
    /* 12 dripping_water       */ {P "drip_hang", 1, .15f, .15f, .50f, 1.0f, 3.f, .90f, .60f,.80f,1},
    /* 13 falling_water        */ {P "drip_fall", 1, .15f, .15f, .30f, .60f, 12.f, .90f, .60f,.80f,1},
    /* 14 dust                 */ {P "generic", 1, .10f, .10f, .50f, 1.2f, 2.f, .85f, 1,1,1},
    /* 15 effect               */ {P "effect", 8, .50f, .50f, .50f, 1.0f, 0.f, .90f, 1,1,1},
    /* 16 elder_guardian       */ {P "generic", 8, .50f, .50f, 1.0f, 2.0f, 0.f, .92f, .70f,.85f,1},
    /* 17 enchanted_hit        */ {P "enchanted_hit", 1, .50f, .50f, .30f, .50f, 0.f, .75f, 1,1,1},
    /* 18 enchant              */ {P "glitter", 8, .50f, .50f, .50f, 1.0f, 0.f, .85f, .80f,.50f,1},
    /* 19 end_rod              */ {P "generic", 8, .50f, .50f, 1.0f, 2.0f, 0.f, .90f, 1,.95f,.60f},
    /* 20 entity_effect        */ {P "generic", 8, .50f, .50f, .80f, 1.5f, 0.f, .85f, 1,1,1},
    /* 21 explosion_emitter    */ {"", 1, 0.f, 0.f, 0.f, 0.f, 0.f, 1.f, 0,0,0},
    /* 22 explosion            */ {P "explosion", 16, .40f, 1.20f, .50f, 1.0f, 1.f, .80f, 1,1,1},
    /* 23 falling_dust         */ {P "generic", 1, .20f, .20f, .50f, 1.0f, 10.f, .90f, .85f,.85f,.85f},
    /* 24 firework             */ {P "spark", 8, .15f, .15f, .40f, .80f, 1.5f, .80f, 1,.90f,.60f},
    /* 25 fishing              */ {P "generic", 8, .20f, .20f, .50f, 1.0f, 4.f, .85f, .70f,.90f,1},
    /* 26 flame                */ {P "flame", 1, .30f, .30f, .30f, .60f, -2.f, .80f, 1,.60f,.20f},
    /* 27 flash                */ {P "flash", 1, .50f, .50f, .10f, .20f, 0.f, .90f, 1,1,1},
    /* 28 happy_villager       */ {P "heart", 1, .40f, .40f, 1.0f, 2.0f, -2.f, .90f, .40f,1,.40f},
    /* 29 composter            */ {P "generic", 8, .30f, .30f, .50f, 1.0f, 6.f, .85f, .60f,.75f,.40f},
    /* 30 heart                */ {P "heart", 1, .40f, .40f, 1.0f, 1.5f, -3.f, .90f, 1,.45f,.55f},
    /* 31 instant_effect       */ {P "generic", 8, .50f, .50f, .40f, .80f, 0.f, .90f, 1,1,1},
    /* 32 item                 */ {P "generic", 1, .25f, .25f, .40f, .80f, 8.f, .90f, 1,1,1},
    /* 33 item_slime           */ {P "generic", 8, .25f, .25f, .50f, 1.0f, 6.f, .85f, .40f,1,.40f},
    /* 34 item_snowball        */ {P "generic", 8, .25f, .25f, .50f, 1.0f, 8.f, .90f, .95f,.97f,1},
    /* 35 large_smoke          */ {P "big_smoke", 12, .50f, 1.50f, 2.0f, 4.0f, -.5f, .75f, .50f,.50f,.50f},
    /* 36 lava                 */ {P "lava", 1, .25f, .25f, .40f, .70f, 8.f, .90f, 1,.50f,.15f},
    /* 37 mycelium             */ {P "generic", 8, .30f, .30f, .50f, 1.0f, 4.f, .85f, .80f,.60f,1},
    /* 38 note                 */ {P "note", 1, .35f, .35f, 1.0f, 1.5f, -1.5f, .90f, 1,.85f,.40f},
    /* 39 poof                 */ {P "generic", 8, .50f, .80f, .30f, .60f, -.5f, .70f, .95f,.95f,.95f},
    /* 40 portal               */ {P "generic", 8, .50f, .50f, 1.0f, 2.0f, -1.f, .85f, .70f,.30f,1},
    /* 41 rain                 */ {P "generic", 8, .15f, .15f, .30f, .60f, 15.f, .95f, .85f,.90f,1},
    /* 42 smoke                */ {P "big_smoke", 12, .30f, .80f, 1.5f, 3.0f, -.3f, .80f, .45f,.45f,.45f},
    /* 43 sneeze               */ {P "generic", 8, .30f, .30f, .50f, 1.0f, 2.f, .85f, .95f,.95f,1},
    /* 44 spit                 */ {P "generic", 8, .30f, .30f, .50f, 1.0f, 6.f, .85f, .60f,1,.30f},
    /* 45 squid_ink            */ {P "generic", 8, .50f, .50f, 1.0f, 2.0f, 0.f, .90f, .15f,.15f,.20f},
    /* 46 sweep_attack         */ {P "sweep", 8, .80f, .80f, .30f, .50f, 0.f, .80f, 1,1,1},
    /* 47 totem_of_undying     */ {P "spark", 8, .20f, .20f, .50f, 1.0f, .5f, .80f, 1,.80f,.30f},
    /* 48 underwater           */ {P "bubble", 1, .15f, .15f, .50f, 1.0f, -3.f, .95f, .70f,.90f,1},
    /* 49 splash               */ {P "splash", 4, .20f, .20f, .30f, .60f, 12.f, .90f, .80f,.90f,1},
    /* 50 witch                */ {P "spell", 8, .50f, .50f, 1.0f, 1.5f, -1.5f, .85f, .70f,.30f,1},
    /* 51 bubble_pop           */ {P "bubble_pop", 5, .20f, .20f, .30f, .50f, -2.f, .85f, .80f,.95f,1},
    /* 52 current_down         */ {P "bubble", 1, .15f, .15f, .50f, 1.0f, 3.f, .95f, .70f,.90f,1},
    /* 53 bubble_column_up     */ {P "bubble", 1, .15f, .15f, .50f, 1.0f, -5.f, .95f, .70f,.90f,1},
    /* 54 nautilus             */ {P "nautilus", 1, .30f, .30f, 1.0f, 2.0f, -1.f, .85f, .70f,.90f,1},
    /* 55 dolphin              */ {P "bubble", 1, .15f, .15f, .50f, 1.0f, -4.f, .95f, .70f,.90f,1},
    /* 56 campfire_cosy_smoke  */ {P "generic", 8, .30f, .60f, 3.0f, 5.0f, -1.f, .80f, .80f,.80f,.80f},
    /* 57 campfire_signal_smoke*/ {P "generic", 8, .30f, .60f, 3.0f, 5.0f, -1.f, .80f, 1,.55f,.25f},
};

constexpr std::size_t kParticleTypeCount =
    sizeof(kParticleTypes) / sizeof(kParticleTypes[0]);

const ParticleTypeInfo* particleTypeInfo(std::int32_t typeId) {
    if (typeId < 0 || static_cast<std::size_t>(typeId) >= kParticleTypeCount)
        return nullptr;
    return &kParticleTypes[typeId];
}

// Resolves the billboard texture for a block-state particle: blockstate ->
// model JSON -> face texture, via the shared BlockModelResolver cache.
std::string blockParticleTexture(std::int32_t stateId) {
    if (stateId < 0) return {};
    const auto& def = block::Blocks::fromRawId(
        static_cast<std::uint16_t>(stateId));
    const auto& model = render::BlockModelResolver::forBlock(def.name);
    if (!model.faces[3].empty()) return model.faces[3];
    if (!model.faces[5].empty()) return model.faces[5];
    return model.faces[0];
}

} // namespace

void ClientFx::spawnParticlePacket(std::int32_t particleType, bool /*longDistance*/,
                                   double x, double y, double z,
                                   float offsetX, float offsetY, float offsetZ,
                                   float speed, int count,
                                   const ParticleParams& params) {
    const ParticleTypeInfo* info = particleTypeInfo(particleType);
    if (!info || info->size0 <= 0.0f) return;
    const int n = count > 0 ? count : 1;
    if (n <= 0 || n > 4096) return;
    std::normal_distribution<double> gauss(0.0, 1.0);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    for (int i = 0; i < n; ++i) {
        GenericParticleFx p;
        p.typeId = particleType;
        // Java ClientPlayNetworkHandler.onParticle: count==0 spawns one
        // particle at the exact position with velocity speed*offset;
        // count>0 jitters the POSITION by gaussian*offset and gives each
        // particle a gaussian*speed velocity.
        double jx, jy, jz, kx, ky, kz;
        if (count == 0) {
            jx = jy = jz = 0.0;
            kx = static_cast<double>(speed) * offsetX;
            ky = static_cast<double>(speed) * offsetY;
            kz = static_cast<double>(speed) * offsetZ;
        } else {
            jx = gauss(rng_) * offsetX;
            jy = gauss(rng_) * offsetY;
            jz = gauss(rng_) * offsetZ;
            kx = gauss(rng_) * speed;
            ky = gauss(rng_) * speed;
            kz = gauss(rng_) * speed;
        }
        p.x = x + jx;
        p.y = y + jy;
        p.z = z + jz;
        // Java Particle velocity ctor: add +-0.4 jitter, then renormalize
        // to a random magnitude f*0.4 with a +0.1 upward bias (per tick;
        // *20 converts to blocks/sec for our frame-rate sim).
        double vx = kx + (unit(rng_) * 2.0 - 1.0) * 0.4;
        double vy = ky + (unit(rng_) * 2.0 - 1.0) * 0.4;
        double vz = kz + (unit(rng_) * 2.0 - 1.0) * 0.4;
        const double mag = std::sqrt(vx * vx + vy * vy + vz * vz);
        const double f = (unit(rng_) + unit(rng_) + 1.0) * 0.15;
        if (mag > 1e-6) {
            p.vx = vx / mag * f * 0.4 * 20.0;
            p.vy = (vy / mag * f * 0.4 + 0.1) * 20.0;
            p.vz = vz / mag * f * 0.4 * 20.0;
        } else {
            p.vy = 0.1 * 20.0;
        }
        p.size0 = info->size0;
        p.size1 = info->size1;
        p.gravity = info->accel;
        p.damp = info->damp;
        p.r = info->r;
        p.g = info->g;
        p.b = info->b;
        p.texBase = info->base;
        p.frameCount = info->frames;
        p.life = info->lifeMin +
            unit(rng_) * (info->lifeMax - info->lifeMin);
        // Type-specific overrides.
        if (particleType == 14) {           // dust: rgb + scale params
            p.r = params.dustR;
            p.g = params.dustG;
            p.b = params.dustB;
            p.size0 = p.size1 = 0.10f * params.dustScale;
        } else if (particleType == 3 || particleType == 23) {
            // block / falling_dust: textured by the block state.
            p.blockStateId = params.blockStateId;
            const std::string tex = blockParticleTexture(params.blockStateId);
            if (!tex.empty()) {
                p.texBase = tex;
                p.frameCount = 1;
            }
            p.size0 = p.size1 = particleType == 23 ? 0.20f : 0.15f;
        } else if (particleType == 32 && params.itemId >= 0) {
            const auto icon = inventory::iconForItem(params.itemId);
            if (!icon.sprite.empty()) {
                p.texBase = icon.sprite;
                p.frameCount = 1;
            } else if (icon.blockCube) {
                // Block-item icon: use the side face texture.
                if (!icon.block.xSide.empty()) {
                    p.texBase = icon.block.xSide;
                    p.frameCount = 1;
                }
            } else if (!icon.blockModelName.empty()) {
                const auto& model = render::BlockModelResolver::forBlock(
                    icon.blockModelName);
                if (!model.faces[3].empty()) {
                    p.texBase = model.faces[3];
                    p.frameCount = 1;
                }
            }
        }
        particles_.push_back(std::move(p));
    }
}

void ClientFx::spawnWorldEvent(std::int32_t eventId, std::int32_t x,
                               std::int32_t y, std::int32_t z,
                               std::int32_t data, bool /*global*/) {
    if (eventId != 2001) return;   // block break
    // Java ClientWorld.addBlockBreakingParticles: a burst of block-dust
    // sprites scattered through the block volume.
    std::uniform_real_distribution<float> pos(-0.5f, 0.5f);
    std::uniform_real_distribution<float> vel(-1.5f, 1.5f);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    const std::string tex = blockParticleTexture(data);
    for (int i = 0; i < 10; ++i) {
        GenericParticleFx p;
        p.typeId = 3;
        p.x = x + 0.5 + pos(rng_);
        p.y = y + 0.5 + pos(rng_);
        p.z = z + 0.5 + pos(rng_);
        p.vx = vel(rng_);
        p.vy = vel(rng_) + 1.0f;
        p.vz = vel(rng_);
        p.size0 = p.size1 = 0.15f + unit(rng_) * 0.10f;
        p.gravity = 9.0f;
        p.damp = 0.90f;
        p.r = p.g = p.b = 0.9f;
        p.life = 0.35f + unit(rng_) * 0.45f;
        if (!tex.empty()) {
            p.texBase = tex;
            p.frameCount = 1;
        } else {
            p.texBase = "minecraft/textures/particle/generic";
            p.frameCount = 8;
        }
        particles_.push_back(std::move(p));
    }
}

void ClientFx::clearTransient() {
    experienceOrbs_.clear();
    dragonDeath_.reset();
    explosionParticles_.clear();
    particles_.clear();
}

} // namespace Client
