#include "entity/FireballEntity.h"

#include "entity/EntityType.h"

#include <algorithm>
#include <cmath>

namespace entity {

namespace {
// Java blaze fireball: 5 damage on hit; ~6s lifetime is generous.
// DragonFireballEntity deals 6 (its lingering cloud adds more).
constexpr int MAX_AGE_TICKS = 120;
constexpr float HIT_DAMAGE = 5.0f;
constexpr float DRAGON_HIT_DAMAGE = 6.0f;
constexpr double HIT_RADIUS = 1.5;
} // namespace

FireballEntity::FireballEntity(int typeId, std::int32_t id,
                               double x, double y, double z)
    : PassiveAnimalEntity(typeId, id, x, y, z) {}

bool FireballEntity::impact(const ai::AiContext& context,
                            double x, double y, double z) {
    bool hurtPlayer = false;
    if (context.nearestPlayer) {
        if (const auto player = context.nearestPlayer()) {
            // Player position is feet; aim point is roughly the chest.
            const double dx = player->x - x;
            const double dy = (player->y + 1.2) - y;
            const double dz = player->z - z;
            hurtPlayer = dx * dx + dy * dy + dz * dz < HIT_RADIUS * HIT_RADIUS;
        }
    }
    const float hitDamage =
        (getType() && getType()->identifier == "minecraft:dragon_fireball")
            ? DRAGON_HIT_DAMAGE : HIT_DAMAGE;
    // Java onEntityHit damages any LivingEntity in range — animals take
    // the hit too (the dragon routes through its phase brain).
    if (context.animalInBox && context.damageAnimal) {
        const Math::Box hitBox(x - 0.5, y - 0.5, z - 0.5,
                               x + 0.5, y + 0.5, z + 0.5);
        if (const std::int32_t target =
                context.animalInBox(hitBox, getId());
            target >= 0) {
            context.damageAnimal(target, hitDamage, x, y, z);
        }
    }
    if (hurtPlayer && context.hurtPlayer)
        context.hurtPlayer(hitDamage, -1, x, z);
    if (onImpact) onImpact(x, y, z);
    // Self-destruct: isDead() removes it on the next advanceAnimalsToNow
    // sweep, which also emits the despawn packet.
    damage(1000.0f);
    return true;
}

void FireballEntity::tickWithCollision(
    const std::function<bool(const Math::Box&)>& collides,
    const ai::AiContext& context) {
    tickStatusEffects();
    if (isDead()) return;
    ++ageTicks_;

    const double nx = x_ + velX_;
    const double ny = y_ + velY_;
    const double nz = z_ + velZ_;
    const auto* def = getType();
    const double halfWidth = def ? def->width * 0.5 : 0.25;
    const double height = def ? def->height : 0.5;
    const Math::Box next(nx - halfWidth, ny, nz - halfWidth,
                         nx + halfWidth, ny + height, nz + halfWidth);

    const bool animalHit = context.animalInBox &&
        context.animalInBox(next, getId()) >= 0;
    if (ageTicks_ >= MAX_AGE_TICKS ||
        (collides && collides(next)) || animalHit ||
        (context.nearestPlayer && [&] {
            const auto player = context.nearestPlayer();
            if (!player) return false;
            const double dx = player->x - nx;
            const double dy = (player->y + 1.2) - ny;
            const double dz = player->z - nz;
            return dx * dx + dy * dy + dz * dz < HIT_RADIUS * HIT_RADIUS;
        }())) {
        impact(context, nx, ny, nz);
        return;
    }

    const float yaw = static_cast<float>(std::atan2(-velX_, velZ_) * 180.0 / M_PI);
    const float pitch = static_cast<float>(
        -std::atan2(velY_, std::hypot(velX_, velZ_)) * 180.0 / M_PI);
    setPosition(nx, ny, nz, yaw, pitch);
}

} // namespace entity
