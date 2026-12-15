#include "client/ClientFx.h"

#include "block/Blocks.h"
#include "inventory/ItemRegistry.h"
#include "render/BlockModelResolver.h"
#include "render/GameRenderer.h"
#include "util/text/JsonValue.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <random>
#include <sstream>
#include <unordered_map>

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
            // Java SpriteBillboardParticle.setSpriteForAge:
            // sprites.get(age * (size-1) / maxAge).
            if (p.texFrames && !p.texFrames->empty() && p.life > 0.0f) {
                const int n = static_cast<int>(p.texFrames->size());
                const int frame = std::clamp(
                    static_cast<int>(p.age * (n - 1) / p.life), 0, n - 1);
                view.texture = (*p.texFrames)[static_cast<std::size_t>(frame)];
            }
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
// 1.16.1 registration order — 72 entries). `name` selects the sprite list
// from assets/minecraft/particles/<name>.json (Java ParticleManager
// .loadTextureList); types with an empty texture list get their sprite
// dynamically (block/item particles) or render nothing (barrier,
// explosion_emitter, elder_guardian's beam is approximated).
// alwaysShow = Java DefaultParticleType(alwaysShow) — bypasses the
// client-side distance/particles-option culling.
// size = billboard quad edge in blocks (approximation of Java's scale),
// life = seconds (Java maxAge ticks / 20 with its random divisor folded
// into the min/max range), accel = blocks/sec^2 downward acceleration
// (negative = buoyant/rising), damp = per-tick velocity retention factor.
struct ParticleTypeInfo {
    const char* name;
    bool alwaysShow;
    float size0, size1;
    float lifeMin, lifeMax; // seconds
    float accel;
    float damp;
    float r, g, b;
};

const ParticleTypeInfo kParticleTypes[] = {
    /* 0 ambient_entity_effect */ {"ambient_entity_effect", false, .35f,.35f, .40f,2.0f, 0.f,.96f, 1,1,1},
    /* 1 angry_villager        */ {"angry_villager", false, .30f,.30f, .80f,.80f,-1.f,.90f, 1,1,1},
    /* 2 barrier (invisible)   */ {"barrier", false, 0.f,0.f, 0.f,0.f, 0.f,1.f, 0,0,0},
    /* 3 block                 */ {"block", false, .15f,.15f, .30f,.80f, 9.f,.90f, .85f,.85f,.85f},
    /* 4 bubble                */ {"bubble", false, .10f,.20f, .40f,2.0f,-1.f,.95f, 1,1,1},
    /* 5 cloud                 */ {"cloud", false, .60f,.90f, 3.0f,5.0f,-.5f,.80f, .95f,.95f,.95f},
    /* 6 crit                  */ {"crit", false, .50f,.50f, .10f,.50f, 0.f,.70f, 1,1,1},
    /* 7 damage_indicator      */ {"damage_indicator", true, .50f,.50f, .30f,.50f, 0.f,.80f, 1,1,1},
    /* 8 dragon_breath         */ {"dragon_breath", false, .50f,.50f, 1.0f,5.0f, 0.f,.85f, .60f,.30f,.90f},
    /* 9 dripping_lava         */ {"dripping_lava", false, .15f,.15f, 4.0f,6.0f, 4.f,.90f, 1.f,.2857f,.0833f},
    /* 10 falling_lava         */ {"falling_lava", false, .15f,.15f, .60f,1.5f, 10.f,.90f, 1.f,.2857f,.0833f},
    /* 11 landing_lava         */ {"landing_lava", false, .15f,.15f, 3.0f,6.0f, 8.f,.90f, 1.f,.2857f,.0833f},
    /* 12 dripping_water       */ {"dripping_water", false, .15f,.15f, 4.0f,6.0f, 3.f,.90f, .2f,.3f,1.f},
    /* 13 falling_water        */ {"falling_water", false, .15f,.15f, .60f,1.5f, 12.f,.90f, .2f,.3f,1.f},
    /* 14 dust                 */ {"dust", false, .10f,.10f, .50f,1.2f, 2.f,.85f, 1,1,1},
    /* 15 effect               */ {"effect", false, .50f,.50f, .50f,1.0f, 0.f,.90f, 1,1,1},
    /* 16 elder_guardian       */ {"elder_guardian", true, .50f,.50f, 1.0f,2.0f, 0.f,.92f, .70f,.85f,1},
    /* 17 enchanted_hit        */ {"enchanted_hit", false, .50f,.50f, .30f,.50f, 0.f,.75f, 1,1,1},
    /* 18 enchant              */ {"enchant", false, .08f,.15f, 1.5f,2.0f, 0.f,.85f, .80f,.50f,1},
    /* 19 end_rod              */ {"end_rod", false, .50f,.50f, 3.0f,3.6f,-1.f,.90f, .95f,.85f,.55f},
    /* 20 entity_effect        */ {"entity_effect", false, .50f,.50f, .40f,2.0f, 0.f,.90f, 1,1,1},
    /* 21 explosion_emitter    */ {"explosion_emitter", true, 0.f,0.f, 0.f,0.f, 0.f,1.f, 0,0,0},
    /* 22 explosion            */ {"explosion", true, .40f,1.20f, .30f,.50f, 1.f,.80f, 1,1,1},
    /* 23 falling_dust         */ {"falling_dust", false, .20f,.20f, .50f,1.0f, 10.f,.90f, .85f,.85f,.85f},
    /* 24 firework             */ {"firework", false, .15f,.15f, 2.4f,3.0f, 1.5f,.80f, 1,.90f,.60f},
    /* 25 fishing              */ {"fishing", false, .20f,.20f, .40f,2.0f, 4.f,.85f, .70f,.90f,1},
    /* 26 flame                */ {"flame", false, .30f,.30f, .30f,.60f,-2.f,.80f, 1,.60f,.20f},
    /* 27 soul_fire_flame      */ {"soul_fire_flame", false, .30f,.30f, .30f,.60f,-2.f,.80f, .55f,.75f,1},
    /* 28 soul                 */ {"soul", false, .60f,.90f, 1.0f,2.0f,-.8f,.92f, .65f,.70f,1},
    /* 29 flash                */ {"flash", false, .50f,.50f, .10f,.20f, 0.f,.90f, 1,1,1},
    /* 30 happy_villager       */ {"happy_villager", false, .40f,.40f, 1.0f,5.0f,-.8f,.90f, 1,1,1},
    /* 31 composter            */ {"composter", false, .30f,.30f, .15f,.40f, 0.f,.90f, 1,1,1},
    /* 32 heart                */ {"heart", false, .40f,.40f, .80f,.80f,-2.f,.90f, 1,.45f,.55f},
    /* 33 instant_effect       */ {"instant_effect", false, .50f,.50f, .40f,2.0f, 0.f,.90f, 1,1,1},
    /* 34 item                 */ {"item", false, .25f,.25f, .40f,.80f, 9.f,.90f, 1,1,1},
    /* 35 item_slime           */ {"item_slime", false, .25f,.25f, .50f,1.0f, 9.f,.85f, .40f,1,.40f},
    /* 36 item_snowball        */ {"item_snowball", false, .25f,.25f, .50f,1.0f, 9.f,.90f, .95f,.97f,1},
    /* 37 large_smoke          */ {"large_smoke", false, .50f,1.50f, 1.5f,4.0f,-.5f,.75f, .50f,.50f,.50f},
    /* 38 lava                 */ {"lava", false, .25f,.25f, .80f,4.0f,-1.f,.90f, 1,.50f,.15f},
    /* 39 mycelium             */ {"mycelium", false, .30f,.30f, 1.0f,5.0f,-.8f,.90f, .90f,.90f,.80f},
    /* 40 note                 */ {"note", false, .35f,.35f, .30f,.30f,-1.5f,.90f, 1,.85f,.40f},
    /* 41 poof                 */ {"poof", true, .50f,.80f, 1.0f,4.0f,-.5f,.70f, .95f,.95f,.95f},
    /* 42 portal               */ {"portal", false, .10f,.15f, 2.0f,2.5f,-1.f,.85f, .75f,.45f,1},
    /* 43 rain                 */ {"rain", false, .15f,.15f, .40f,2.0f, 15.f,.95f, .85f,.90f,1},
    /* 44 smoke                */ {"smoke", false, .30f,.80f, .60f,4.0f,-1.f,.80f, .45f,.45f,.45f},
    /* 45 sneeze               */ {"sneeze", false, .30f,.30f, 1.0f,5.0f,-.5f,.80f, 1,.25f,.55f},
    /* 46 spit                 */ {"spit", true, .30f,.30f, .50f,1.0f, 5.f,.85f, .55f,.90f,.35f},
    /* 47 squid_ink            */ {"squid_ink", true, .50f,.50f, .30f,1.5f, 0.f,.90f, .02f,.02f,.02f},
    /* 48 sweep_attack         */ {"sweep_attack", true, .80f,.80f, .20f,.20f, 0.f,.80f, 1,1,1},
    /* 49 totem_of_undying     */ {"totem_of_undying", false, .20f,.20f, 3.0f,3.6f, .5f,.80f, 1,.80f,.30f},
    /* 50 underwater           */ {"underwater", false, .15f,.20f, .80f,4.8f,-2.f,.95f, .70f,.90f,1},
    /* 51 splash               */ {"splash", false, .20f,.20f, .30f,.60f, 12.f,.90f, .80f,.90f,1},
    /* 52 witch                */ {"witch", false, .50f,.50f, 1.0f,1.5f,-1.5f,.85f, .60f,0,.60f},
    /* 53 bubble_pop           */ {"bubble_pop", false, .20f,.20f, .20f,.20f,-2.f,.85f, .80f,.95f,1},
    /* 54 current_down         */ {"current_down", false, .15f,.25f, 1.5f,4.5f, 2.f,.95f, .70f,.90f,1},
    /* 55 bubble_column_up     */ {"bubble_column_up", false, .15f,.30f, 2.0f,10.0f,-4.f,.95f, .70f,.90f,1},
    /* 56 nautilus             */ {"nautilus", false, .30f,.30f, 1.5f,2.0f,-1.f,.85f, .70f,.90f,1},
    /* 57 dolphin              */ {"dolphin", false, .15f,.25f, .50f,2.5f,-3.f,.95f, .30f,.50f,1},
    /* 58 campfire_cosy_smoke  */ {"campfire_cosy_smoke", true, .50f,.90f, 4.0f,6.5f,-.2f,.80f, .80f,.80f,.80f},
    /* 59 campfire_signal_smoke*/ {"campfire_signal_smoke", true, .50f,.90f, 14.0f,16.5f,-.2f,.80f, 1,.55f,.25f},
    /* 60 dripping_honey       */ {"dripping_honey", false, .15f,.15f, 4.0f,6.0f, 2.f,.90f, .622f,.508f,.082f},
    /* 61 falling_honey        */ {"falling_honey", false, .15f,.15f, .60f,1.5f, 8.f,.90f, .582f,.448f,.082f},
    /* 62 landing_honey        */ {"landing_honey", false, .15f,.15f, 6.0f,10.0f, 8.f,.90f, .522f,.408f,.082f},
    /* 63 falling_nectar       */ {"falling_nectar", false, .15f,.15f, .80f,4.8f, 5.f,.90f, .92f,.782f,.72f},
    /* 64 ash                  */ {"ash", false, .20f,.35f, 1.0f,2.0f, .5f,.98f, .55f,.55f,.55f},
    /* 65 crimson_spore        */ {"crimson_spore", false, .15f,.25f, .80f,2.0f, 0.f,.95f, .9f,.4f,.5f},
    /* 66 warped_spore         */ {"warped_spore", false, .15f,.25f, .80f,2.0f,-1.f,.95f, .1f,.1f,.3f},
    /* 67 dripping_obsidian_tear*/ {"dripping_obsidian_tear", false, .15f,.15f, 4.0f,6.0f, 2.f,.90f, .5117f,.0313f,.8906f},
    /* 68 falling_obsidian_tear*/ {"falling_obsidian_tear", false, .15f,.15f, .60f,1.5f, 8.f,.90f, .5117f,.0313f,.8906f},
    /* 69 landing_obsidian_tear*/ {"landing_obsidian_tear", false, .15f,.15f, 1.4f,7.0f, 8.f,.90f, .5117f,.0313f,.8906f},
    /* 70 reverse_portal       */ {"reverse_portal", false, .15f,.25f, 3.0f,3.0f,-1.f,.85f, .75f,.55f,1},
    /* 71 white_ash            */ {"white_ash", false, .20f,.35f, 1.0f,2.0f, .4f,.98f, .95f,.95f,.95f},
};

constexpr std::size_t kParticleTypeCount =
    sizeof(kParticleTypes) / sizeof(kParticleTypes[0]);

const ParticleTypeInfo* particleTypeInfo(std::int32_t typeId) {
    if (typeId < 0 || static_cast<std::size_t>(typeId) >= kParticleTypeCount)
        return nullptr;
    return &kParticleTypes[typeId];
}

// Java ParticleTypes parameterized ids (registry order above):
//   3  block         -> varint block state id
//   14 dust          -> 4 floats (r, g, b, scale)
//   23 falling_dust  -> varint block state id
//   34 item          -> varint item id + byte count (NBT ignored: only
//                       the icon matters for the particle visual).
//   35 item_slime    -> slime_ball icon   36 item_snowball -> snowball icon
constexpr bool isBlockStateType(std::int32_t t) { return t == 3 || t == 23; }
constexpr bool isItemType(std::int32_t t) { return t == 34 || t == 35 || t == 36; }

// Loads the ordered sprite list for a particle type from
// <assetRoot>/minecraft/particles/<name>.json — the same files vanilla's
// ParticleManager.loadTextureList consumes. Cached per type id; returns
// a shared empty vector for types with no sprite list (dynamic/invisible).
std::shared_ptr<const std::vector<std::string>> particleFrames(
    std::int32_t typeId, const std::filesystem::path& assetRoot) {
    static std::unordered_map<std::int32_t,
        std::shared_ptr<const std::vector<std::string>>> cache;
    static const auto empty =
        std::make_shared<const std::vector<std::string>>();
    const auto it = cache.find(typeId);
    if (it != cache.end()) return it->second;

    std::shared_ptr<const std::vector<std::string>> frames = empty;
    const ParticleTypeInfo* info = particleTypeInfo(typeId);
    if (info && !assetRoot.empty() && info->name[0] != '\0') {
        const auto jsonPath = assetRoot / "minecraft" / "particles" /
                              (std::string(info->name) + ".json");
        std::ifstream file(jsonPath);
        if (file) {
            std::ostringstream buffer;
            buffer << file.rdbuf();
            try {
                const Texts::JsonValue root = Texts::JsonValue::parse(buffer.str());
                if (root.contains("textures")) {
                    auto list = std::make_shared<std::vector<std::string>>();
                    for (const auto& tex : root.at("textures").asArray()) {
                        std::string id = tex.asString();           // "minecraft:effect_7"
                        const auto colon = id.find(':');
                        if (colon != std::string::npos) id = id.substr(colon + 1);
                        list->push_back("minecraft/textures/particle/" + id + ".png");
                    }
                    if (!list->empty()) frames = std::move(list);
                }
            } catch (...) {
                // Missing/malformed json -> invisible particle.
            }
        }
    }
    cache.emplace(typeId, frames);
    return frames;
}

// One-off texture override for block/item-parameterized particles.
std::shared_ptr<const std::vector<std::string>> singleFrameTexture(
    const std::string& texture) {
    static std::unordered_map<std::string,
        std::shared_ptr<const std::vector<std::string>>> cache;
    const auto it = cache.find(texture);
    if (it != cache.end()) return it->second;
    auto list = std::make_shared<std::vector<std::string>>();
    if (!texture.empty()) list->push_back(texture);
    auto frames = std::shared_ptr<const std::vector<std::string>>(std::move(list));
    cache.emplace(texture, frames);
    return frames;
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

// Item icon texture for the item-parameterized particle types.
std::string itemParticleTexture(std::int32_t itemId) {
    if (itemId < 0) return {};
    const auto icon = inventory::iconForItem(itemId);
    if (!icon.sprite.empty()) return icon.sprite;
    if (icon.blockCube) {
        if (!icon.block.xSide.empty()) return icon.block.xSide;
    } else if (!icon.blockModelName.empty()) {
        const auto& model = render::BlockModelResolver::forBlock(
            icon.blockModelName);
        if (!model.faces[3].empty()) return model.faces[3];
    }
    return {};
}

// Fixed-icon lookup for item_slime / item_snowball (Java
// CrackParticle.SlimeballFactory / SnowballFactory use those items).
std::int32_t fixedItemParticleId(std::int32_t typeId) {
    const char* name = typeId == 35 ? "minecraft:slime_ball"
                                    : "minecraft:snowball";
    if (const auto* def = inventory::ItemRegistry::byIdentifier(name))
        return def->id;
    return -1;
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
        p.texFrames = particleFrames(particleType, assetRoot_);
        p.life = info->lifeMin +
            unit(rng_) * (info->lifeMax - info->lifeMin);
        // Type-specific overrides.
        if (particleType == 14) {           // dust: rgb + scale params
            p.r = params.dustR;
            p.g = params.dustG;
            p.b = params.dustB;
            p.size0 = p.size1 = 0.10f * params.dustScale;
            // Java RedDustParticle: maxAge ~8/(rand*.8+.2)*scale ticks.
            p.life = (0.4f + unit(rng_) * 1.6f) *
                     std::max(0.05f, params.dustScale);
        } else if (isBlockStateType(particleType)) {
            // block / falling_dust: textured by the block state.
            p.blockStateId = params.blockStateId;
            const std::string tex = blockParticleTexture(params.blockStateId);
            if (!tex.empty()) p.texFrames = singleFrameTexture(tex);
            p.size0 = p.size1 = particleType == 23 ? 0.20f : 0.15f;
        } else if (isItemType(particleType)) {
            // item / item_slime / item_snowball: item icon texture.
            const std::int32_t itemId = particleType == 34
                ? params.itemId : fixedItemParticleId(particleType);
            const std::string tex = itemParticleTexture(itemId);
            if (!tex.empty()) p.texFrames = singleFrameTexture(tex);
        } else if (particleType == 0 || particleType == 20) {
            // ambient_entity_effect / entity_effect: Java SpellParticle
            // .EntityFactory colors the particle from the velocity args.
            p.r = static_cast<float>(kx);
            p.g = static_cast<float>(ky);
            p.b = static_cast<float>(kz);
        } else if (particleType == 16 &&
                   (!p.texFrames || p.texFrames->empty())) {
            // ElderGuardianAppearanceParticle renders an entity-attached
            // beam quad (no billboard sprites in its JSON); approximate
            // with the generic sprite like the pre-registry table did.
            p.texFrames = singleFrameTexture(
                "minecraft/textures/particle/generic_0.png");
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
        p.texFrames = tex.empty() ? particleFrames(3, assetRoot_)
                                  : singleFrameTexture(tex);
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
