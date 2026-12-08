#include "entity/ai/goal/CreeperFuseGoal.h"

#include "entity/PassiveAnimalEntity.h"

#include <cmath>

namespace entity::ai {
namespace {

bool playerAttackable(const AiContext* context) {
    return !context || !context->playerAttackable ||
           context->playerAttackable();
}

} // namespace

CreeperFuseGoal::CreeperFuseGoal(PassiveAnimalEntity& mob)
    : mob_(mob) {
    setControls({GoalControl::MOVE});
}

bool CreeperFuseGoal::canStart() {
    if (!context_ || !context_->nearestPlayer) return false;
    const auto player = context_->nearestPlayer();
    if (!player || !playerAttackable(context_)) return false;
    const double dx = player->x - mob_.getX();
    const double dz = player->z - mob_.getZ();
    return dx * dx + dz * dz <= 16.0 * 16.0 || fuseTime_ >= 0;
}

bool CreeperFuseGoal::shouldContinue() {
    if (!context_ || !context_->nearestPlayer) return fuseTime_ >= 0;
    const auto player = context_->nearestPlayer();
    if (!player) return fuseTime_ >= 0;
    const double dx = player->x - mob_.getX();
    const double dz = player->z - mob_.getZ();
    // Java creeper keeps the fuse once lit unless the target escapes
    // well outside the blast radius.
    return fuseTime_ >= 0 || dx * dx + dz * dz <= 16.0 * 16.0;
}

void CreeperFuseGoal::start() {
    fuseTime_ = -1;
}

void CreeperFuseGoal::stop() {
    mob_.setSteerVelocity(0.0, 0.0);
    fuseTime_ = -1;
}

void CreeperFuseGoal::tick() {
    if (!context_ || !context_->nearestPlayer) return;
    const auto player = context_->nearestPlayer();
    if (!player) return;

    const double dx = player->x - mob_.getX();
    const double dz = player->z - mob_.getZ();
    const double distXZ = std::sqrt(dx * dx + dz * dz);

    if (fuseTime_ < 0) {
        // Approach; Java creepers also jump 1-block ledges.
        if (distXZ > 2.5) {
            const double inv = distXZ > 1.0e-3 ? 1.0 / distXZ : 0.0;
            mob_.setSteerVelocity(dx * inv * 0.25, dz * inv * 0.25);
        } else {
            mob_.setSteerVelocity(0.0, 0.0);
        }
        if (distXZ < 3.0 && mob_.isOnGround()) {
            fuseTime_ = 30;   // Java CreeperEntity fuse: 30 ticks
        }
        return;
    }

    // Fused: stand still and count down (Java swells in place and always
    // detonates — outrunning the fuse does not defuse a creeper).
    mob_.setSteerVelocity(0.0, 0.0);
    if (--fuseTime_ <= 0) {
        fuseTime_ = -1;
        if (context_->explode) {
            context_->explode(mob_.getX(), mob_.getY() + 0.9, mob_.getZ(), 3.0f);
        }
        // Java creeper dies in its own explosion.
        mob_.damage(mob_.getMaxHealth() * 2.0f);
    }
}

} // namespace entity::ai
