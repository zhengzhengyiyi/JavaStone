#include "entity/ai/goal/HostileMeleeGoal.h"

#include "entity/PassiveAnimalEntity.h"

#include <cmath>

namespace entity::ai {
namespace {

// Creative/spectator players provoke nothing and aren't attack targets.
bool playerAttackable(const AiContext* context) {
    return !context || !context->playerAttackable ||
           context->playerAttackable();
}

} // namespace

HostileMeleeGoal::HostileMeleeGoal(PassiveAnimalEntity& mob, double speed,
                                   float damage, double reach,
                                   int attackCooldownTicks, int effectId,
                                   int effectAmplifier,
                                   int effectDurationTicks, double aggroRange,
                                   bool provokedOnly,
                                   std::function<bool(const AiContext&)>
                                       targetGate)
    : mob_(mob), speed_(speed), damage_(damage), reach_(reach),
      cooldownTicks_(attackCooldownTicks), effectId_(effectId),
      effectAmplifier_(effectAmplifier),
      effectDurationTicks_(effectDurationTicks), aggroRange_(aggroRange),
      provokedOnly_(provokedOnly), targetGate_(std::move(targetGate)) {
    setControls({GoalControl::MOVE});
}

bool HostileMeleeGoal::canStart() {
    if (!context_ || !context_->nearestPlayer) return false;
    const auto player = context_->nearestPlayer();
    if (!player) return false;
    if (!playerAttackable(context_)) return false;
    const double dx = player->x - mob_.getX();
    const double dy = player->y - mob_.getY();
    const double dz = player->z - mob_.getZ();
    const double distSq = dx * dx + dy * dy + dz * dz;
    // Java NeutralMob: unprovoked neutrals never initiate combat.
    if (provokedOnly_ && mob_.getFleeTime() <= 0) return false;
    // Java MobEntity.targetSelector: hurt mobs aggro instantly even
    // outside the normal follow range. RevengeGoal has no day/water
    // predicate, so provoked mobs bypass targetGate_ (DrownedEntity's
    // method_7012 only gates natural FollowTargetGoal acquisition).
    if (mob_.getFleeTime() > 0) {
        provoked_ = true;
        return true;
    }
    if (targetGate_ && !targetGate_(*context_)) return false;
    provoked_ = false;
    return distSq <= aggroRange_ * aggroRange_;
}

bool HostileMeleeGoal::shouldContinue() {
    if (provokedOnly_ && mob_.getFleeTime() <= 0) return false;
    if (!context_ || !context_->nearestPlayer) return false;
    const auto player = context_->nearestPlayer();
    if (!player || !playerAttackable(context_)) return false;
    if (!provoked_ && targetGate_ && !targetGate_(*context_)) return false;
    const double dx = player->x - mob_.getX();
    const double dz = player->z - mob_.getZ();
    // De-aggro leash: Java mobs drop the target past ~targetRange*1.5.
    return provoked_ ? (dx * dx + dz * dz <= 48.0 * 48.0)
                     : (dx * dx + dz * dz <= (aggroRange_ * 1.5) *
                                               (aggroRange_ * 1.5));
}

void HostileMeleeGoal::start() {
    attackCooldown_ = 0;
}

void HostileMeleeGoal::stop() {
    mob_.setSteerVelocity(0.0, 0.0);
    provoked_ = false;
}

void HostileMeleeGoal::tick() {
    if (!context_ || !context_->nearestPlayer || !context_->hurtPlayer)
        return;
    const auto player = context_->nearestPlayer();
    if (!player) return;

    const double dx = player->x - mob_.getX();
    const double dy = (player->y + 1.0) - mob_.getY();
    const double dz = player->z - mob_.getZ();
    const double distXZ = std::sqrt(dx * dx + dz * dz);

    // Face the player (Java MobEntity.lookControl).
    if (distXZ > 1.0e-3) {
        const float desiredYaw =
            static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(turnTowards(mob_.getYaw(), desiredYaw, 25.0f),
                         mob_.getPitch());
    }

    if (attackCooldown_ > 0) --attackCooldown_;

    if (distXZ < reach_ && std::abs(dy) < 2.5) {
        mob_.setSteerVelocity(0.0, 0.0);
        if (attackCooldown_ <= 0) {
            attackCooldown_ = cooldownTicks_;
            context_->hurtPlayer(damage_, mob_.getId(),
                                 mob_.getX(), mob_.getZ());
            // Java LivingEntity.onAttacking -> status effect on hit
            // (husk hunger, wither skeleton wither, cave spider poison).
            if (effectId_ >= 0 && context_->applyPlayerEffect) {
                context_->applyPlayerEffect(effectId_, effectAmplifier_,
                                            effectDurationTicks_);
            }
        }
        return;
    }

    const double inv = distXZ > 1.0e-3 ? 1.0 / distXZ : 0.0;
    const double steer = mob_.goalSteerSpeed(speed_, 1.0);
    mob_.setSteerVelocity(dx * inv * steer, dz * inv * steer);
    // Step up 1-block ledges like Java's pathfinding-free mobs do.
    if (dy > 1.0 && mob_.isOnGround()) mob_.requestJump();
}

} // namespace entity::ai
