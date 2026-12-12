#include "entity/ai/goal/HostileRangedGoal.h"

#include "entity/EntityType.h"
#include "entity/PassiveAnimalEntity.h"

#include <cmath>
#include <utility>

namespace entity::ai {
namespace {

bool playerAttackable(const AiContext* context) {
    return !context || !context->playerAttackable ||
           context->playerAttackable();
}

} // namespace

HostileRangedGoal::HostileRangedGoal(PassiveAnimalEntity& mob, double speed,
                                     int shootCooldownTicks, int effectId,
                                     int effectAmplifier,
                                     int effectDurationTicks, float arrowDamage,
                                     double preferredRange,
                                     std::function<bool(const AiContext&)> targetGate)
    : mob_(mob), speed_(speed), cooldownTicks_(shootCooldownTicks),
      effectId_(effectId), effectAmplifier_(effectAmplifier),
      effectDurationTicks_(effectDurationTicks), arrowDamage_(arrowDamage),
    preferredRange_(preferredRange), targetGate_(std::move(targetGate)),
      rng_(static_cast<std::uint32_t>(mob.getId()) * 2654435761u +
           0x9e3779b9u) {
    setControls({GoalControl::MOVE, GoalControl::LOOK});
}

bool HostileRangedGoal::canStart() {
    if (!context_ || !context_->nearestPlayer || !context_->shootProjectile)
        return false;
    const auto player = context_->nearestPlayer();
    if (!player || !playerAttackable(context_)) return false;
    if (targetGate_ && !targetGate_(*context_)) return false;
    if (targetGate_ && !targetGate_(*context_)) return false;
    const double dx = player->x - mob_.getX();
    const double dy = player->y - mob_.getY();
    const double dz = player->z - mob_.getZ();
    return dx * dx + dy * dy + dz * dz <= 24.0 * 24.0;
}

bool HostileRangedGoal::shouldContinue() {
    return canStart();
}

void HostileRangedGoal::start() {
    shootTimer_ = 30;   // Java bow draw: first shot after ~1.5s
    strafeDir_ = 1;
}

void HostileRangedGoal::stop() {
    mob_.setSteerVelocity(0.0, 0.0);
}

void HostileRangedGoal::tick() {
    if (!context_ || !context_->nearestPlayer || !context_->shootProjectile)
        return;
    const auto player = context_->nearestPlayer();
    if (!player) return;

    const double dx = player->x - mob_.getX();
    const double dy = (player->y + 1.4) - (mob_.getY() + 1.4);
    const double dz = player->z - mob_.getZ();
    const double distXZ = std::sqrt(dx * dx + dz * dz);
    const double dist = std::sqrt(distXZ * distXZ + dy * dy);

    // Face the player.
    if (distXZ > 1.0e-3) {
        const float desiredYaw =
            static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(entity::ai::turnTowards(mob_.getYaw(), desiredYaw,
                                                 25.0f),
                         mob_.getPitch());
    }

    // Range keeping: approach when far, back off when too close,
    // strafe while in the firing band (Java BowAttackGoal strafe).
    // Java MoveControl: navSpeed * GENERIC_MOVEMENT_SPEED -> accel;
    // goalSteerSpeed reproduces the terminal velocity (legacy fallback
    // keeps the old raw speed_ behavior for attribute-less mobs).
    const double steerSpeed = mob_.goalSteerSpeed(speed_, 1.0);
    double mx = 0.0, mz = 0.0;
    if (distXZ > preferredRange_ + 4.0) {
        mx = dx / distXZ * steerSpeed;
        mz = dz / distXZ * steerSpeed;
    } else if (distXZ < preferredRange_ - 3.0) {
        mx = -dx / distXZ * steerSpeed * 0.6;
        mz = -dz / distXZ * steerSpeed * 0.6;
    } else {
        // Strafe perpendicular; flip direction periodically.
        if ((shootTimer_ % 60) == 0)
            strafeDir_ = (rng_() & 1) ? 1 : -1;
        mx = (-dz / distXZ) * strafeDir_ * steerSpeed * 0.7;
        mz = (dx / distXZ) * strafeDir_ * steerSpeed * 0.7;
        if (mob_.isOnGround() && dy > 1.0) mob_.requestJump();
    }
    mob_.setSteerVelocity(mx, mz);

    if (shootTimer_ > 0) --shootTimer_;
    if (shootTimer_ <= 0 && dist < 24.0 &&
        (!context_->hasLineOfSight ||
         context_->hasLineOfSight(
             Math::Vec3d(mob_.getX(), mob_.getY() + 1.5, mob_.getZ()),
             Math::Vec3d(player->x, player->y + 1.2, player->z)))) {
        shootTimer_ = cooldownTicks_;
        // Java arrow launch: direction to the target's chest with a
        // small gaussian spread; speed ~1.8 blocks/tick.
        const double ex = player->x - mob_.getX();
        const double ey = (player->y + 1.2) - (mob_.getY() + 1.5);
        const double ez = player->z - mob_.getZ();
        const double len = std::sqrt(ex * ex + ey * ey + ez * ez);
        if (len > 1.0e-4) {
            std::normal_distribution<double> spread(0.0, 0.01);
            const double speed = 1.8;
            entity::ai::AiContext::ProjectileShot shot;
            shot.typeId = EntityTypes::registry().getId("minecraft:arrow");
            shot.x = mob_.getX();
            shot.y = mob_.getY() + 1.5;
            shot.z = mob_.getZ();
            shot.vx = (ex / len + spread(rng_)) * speed;
            shot.vy = (ey / len + spread(rng_)) * speed;
            shot.vz = (ez / len + spread(rng_)) * speed;
            shot.damage = arrowDamage_;
            shot.effectId = effectId_;
            shot.effectAmplifier = effectAmplifier_;
            shot.effectDurationTicks = effectDurationTicks_;
            shot.ownerId = mob_.getId();
            shot.dimension = mob_.getDimension();
            context_->shootProjectile(shot);
        }
    }
}

} // namespace entity::ai
