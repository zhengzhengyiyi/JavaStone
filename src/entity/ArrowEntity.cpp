#include "entity/ArrowEntity.h"

#include "entity/EntityType.h"

#include <algorithm>
#include <cmath>

namespace entity {

namespace {
// Java ArrowEntity: gravity 0.05/tick, air drag 0.99; sticks for a
// while then despawns; ~60s max flight.
constexpr int MAX_AGE_TICKS = 1200;
constexpr int STUCK_TICKS = 200;
constexpr double HIT_RADIUS = 0.7;
} // namespace

ArrowEntity::ArrowEntity(int typeId, std::int32_t id,
                         double x, double y, double z)
    : PassiveAnimalEntity(typeId, id, x, y, z) {
    // Arrows are not living mobs: no AI, no fire damage, tiny box.
    setBurnDamageEnabled(false);
}

void ArrowEntity::tickWithCollision(
    const std::function<bool(const Math::Box&)>& collides,
    const ai::AiContext& context) {
    tickStatusEffects();
    if (isDead()) return;
    ++ageTicks_;

    if (stuckTicks_ >= 0) {
        // Lodged in a block: shake timer, then despawn (Java keeps the
        // arrow ~60 ticks; ours a bit longer so players can see it).
        if (++stuckTicks_ >= STUCK_TICKS || ageTicks_ >= MAX_AGE_TICKS)
            damage(1000.0f);
        return;
    }

    // Java ArrowEntity motion: drag then gravity.
    velX_ *= 0.99; velY_ = velY_ * 0.99 - 0.05; velZ_ *= 0.99;

    const double nx = x_ + velX_;
    const double ny = y_ + velY_;
    const double nz = z_ + velZ_;
    const auto* def = getType();
    const double halfWidth = def ? def->width * 0.5 : 0.1;
    const double height = def ? def->height : 0.1;
    const Math::Box next(nx - halfWidth, ny, nz - halfWidth,
                         nx + halfWidth, ny + height, nz + halfWidth);

    // Player hit check (Java onEntityHit -> damageEntity). Java
    // ProjectileEntity.getEntityCollision ignores the owner for the
    // first 5 ticks in air (entity == getOwner() && ticksInAir < 5) —
    // without it a fresh arrow clips its own shooter at spawn.
    // ownerId_ == 1 is the integrated-server player entity id.
    const bool ownerImmune = ageTicks_ < 5 && ownerId_ == 1;
    if (context.nearestPlayer && context.hurtPlayer && !ownerImmune) {
        if (const auto player = context.nearestPlayer()) {
            const double dx = player->x - nx;
            const double dy = (player->y + 1.1) - ny;
            const double dz = player->z - nz;
            if (dx * dx + dy * dy + dz * dz < HIT_RADIUS * HIT_RADIUS) {
                context.hurtPlayer(damage_, static_cast<int>(ownerId_),
                                   nx, nz);
                if (effectId_ >= 0 && context.applyPlayerEffect) {
                    context.applyPlayerEffect(effectId_, effectAmplifier_,
                                              effectDurationTicks_);
                }
                damage(1000.0f);
                return;
            }
        }
    }

    // Java onEntityHit: arrows strike the first LivingEntity they
    // touch — animals take damage, the dragon routes through its phase
    // brain (sitting phases negate projectiles like Java).
    if (context.animalInBox && context.damageAnimal) {
        // Java ignores the arrow's shooter (ownerId_) on impact.
        std::int32_t target = context.animalInBox(next, getId());
        if (target == ownerId_) target = -1;
        if (target >= 0) {
            context.damageAnimal(target, damage_, nx, ny, nz);
            // Java sticks the arrow in the struck entity.
            stuckTicks_ = 0;
            setPosition(nx, ny, nz);
            velX_ = velY_ = velZ_ = 0.0;
            return;
        }
    }

    if (ageTicks_ >= MAX_AGE_TICKS ||
        (collides && collides(next))) {
        // Stick into the block (Java sets inGround + pickup delay).
        stuckTicks_ = 0;
        setPosition(nx, ny, nz);
        velX_ = velY_ = velZ_ = 0.0;
        return;
    }

    const float yaw = static_cast<float>(std::atan2(-velX_, velZ_) * 180.0 / M_PI);
    const float pitch = static_cast<float>(
        -std::atan2(velY_, std::hypot(velX_, velZ_)) * 180.0 / M_PI);
    setPosition(nx, ny, nz, yaw, pitch);
    // Keep the physics-velocity fields in sync for knockback-style
    // readers (EntityDamageS2CPacket velocity fields).
    setVelocity(velX_, velY_, velZ_);
}

} // namespace entity
