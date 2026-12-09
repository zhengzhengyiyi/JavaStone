#include "client/ClientFx.h"

#include "render/GameRenderer.h"

#include <algorithm>
#include <array>
#include <cmath>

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

void ClientFx::clearTransient() {
    experienceOrbs_.clear();
    dragonDeath_.reset();
    explosionParticles_.clear();
}

} // namespace Client
