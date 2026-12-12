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

// Port of Java CreeperIgniteGoal.canStart: the fuse keeps running while
// fuseSpeed > 0, or starts when the target is within 3 blocks. fuseTime_
// (Java currentFuseTime) > 0 keeps the goal alive so a lit fuse can finish
// defusing — Java achieves the same via the entity tick applying
// fuseSpeed even while the goal is inactive.
bool CreeperFuseGoal::canStart() {
    if (fuseSpeed_ > 0 || fuseTime_ > 0) return true;
    if (!context_ || !context_->nearestPlayer) return false;
    const auto player = context_->nearestPlayer();
    if (!player || !playerAttackable(context_)) return false;
    return distSqTo(*player) < 9.0;
}

bool CreeperFuseGoal::shouldContinue() {
    return canStart();
}

void CreeperFuseGoal::start() {
    mob_.setSteerVelocity(0.0, 0.0);
}

void CreeperFuseGoal::stop() {
    mob_.setSteerVelocity(0.0, 0.0);
    mob_.setSwellProgress(fuseTime_ > 0 ? fuseTime_ / 28.0f : 0.0f);
}

double CreeperFuseGoal::distSqTo(const Math::Vec3d& player) const {
    const double dx = player.x - mob_.getX();
    const double dy = player.y - mob_.getY();
    const double dz = player.z - mob_.getZ();
    return dx * dx + dy * dy + dz * dz;
}

void CreeperFuseGoal::tick() {
    const auto player = (context_ && context_->nearestPlayer)
        ? context_->nearestPlayer() : std::nullopt;

    // Java CreeperIgniteGoal.tick: fuseSpeed = 1 only while the target is
    // within 7 blocks (49 sq) AND visible; otherwise -1 defuses the fuse.
    // Losing the target entirely also defuses.
    int speed = -1;
    if (player && playerAttackable(context_)) {
        const double d2 = distSqTo(*player);
        const bool visible =
            !context_->hasLineOfSight ||
            context_->hasLineOfSight(
                Math::Vec3d(mob_.getX(), mob_.getY() + 1.4, mob_.getZ()),
                Math::Vec3d(player->x, player->y + 1.6, player->z));
        if (d2 <= 49.0 && visible) speed = 1;
    }
    fuseSpeed_ = speed;

    // Java CreeperEntity.tick: currentFuseTime += fuseSpeed, clamped to
    // [0, fuseTime=30]; reaching 30 detonates.
    fuseTime_ += fuseSpeed_;
    if (fuseTime_ < 0) fuseTime_ = 0;
    if (fuseTime_ > 30) fuseTime_ = 30;

    // Java getClientFuseTime denominator: fuseTime - 2 = 28.
    mob_.setSwellProgress(fuseTime_ > 0 ? fuseTime_ / 28.0f : 0.0f);

    if (fuseTime_ <= 0) {
        // Not lit: approach the target like before (Java creepers only
        // ignite at 3 blocks; the approach is our addition for pace).
        if (player) {
            const double dx = player->x - mob_.getX();
            const double dz = player->z - mob_.getZ();
            const double distXZ = std::sqrt(dx * dx + dz * dz);
            if (distXZ > 2.5) {
                const double inv = distXZ > 1.0e-3 ? 1.0 / distXZ : 0.0;
                const double steer = mob_.goalSteerSpeed(1.0, 0.25);
                mob_.setSteerVelocity(dx * inv * steer,
                                      dz * inv * steer);
            } else {
                mob_.setSteerVelocity(0.0, 0.0);
            }
        } else {
            mob_.setSteerVelocity(0.0, 0.0);
        }
        return;
    }

    // Lit (or defusing): stand still while the fuse resolves, matching
    // Java where the ignite goal owns MOVE and stops navigation.
    mob_.setSteerVelocity(0.0, 0.0);

    if (fuseTime_ >= 30) {
        fuseTime_ = 0;
        fuseSpeed_ = 0;
        mob_.setSwellProgress(0.0f);
        if (context_->explode) {
            context_->explode(mob_.getX(), mob_.getY() + 0.9, mob_.getZ(), 3.0f);
        }
        // Java creeper dies in its own explosion.
        mob_.damage(mob_.getMaxHealth() * 2.0f);
    }
}

} // namespace entity::ai
