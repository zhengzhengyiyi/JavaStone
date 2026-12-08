#include "entity/ai/goal/MobLeapGoal.h"

#include "entity/PassiveAnimalEntity.h"

#include <cmath>

namespace entity::ai {
namespace {

bool playerAttackable(const AiContext* context) {
    return !context || !context->playerAttackable ||
           context->playerAttackable();
}

} // namespace

MobLeapGoal::MobLeapGoal(PassiveAnimalEntity& mob) : mob_(mob) {
    setControls({GoalControl::MOVE, GoalControl::JUMP});
}

bool MobLeapGoal::canStart() {
    if (!context_ || !context_->nearestPlayer) return false;
    const auto player = context_->nearestPlayer();
    if (!player || !playerAttackable(context_)) return false;
    const double dx = player->x - mob_.getX();
    const double dz = player->z - mob_.getZ();
    return dx * dx + dz * dz <= 9.0;   // within ~3 blocks
}

bool MobLeapGoal::shouldContinue() {
    return canStart();
}

void MobLeapGoal::start() {
    leapCooldown_ = 15;
}

void MobLeapGoal::stop() {}

void MobLeapGoal::tick() {
    if (leapCooldown_ > 0) --leapCooldown_;
    if (!context_ || !context_->nearestPlayer) return;
    const auto player = context_->nearestPlayer();
    if (!player) return;

    const double dx = player->x - mob_.getX();
    const double dz = player->z - mob_.getZ();
    const double distXZ = std::sqrt(dx * dx + dz * dz);
    // Leap toward the player when grounded and off cooldown; the
    // forward boost carries through the jump arc.
    if (leapCooldown_ <= 0 && mob_.isOnGround() && distXZ > 0.5) {
        leapCooldown_ = 20;
        const double inv = 1.0 / distXZ;
        mob_.setSteerVelocity(dx * inv * 0.45, dz * inv * 0.45);
        mob_.requestJumpPower(0.55);
    }
}

} // namespace entity::ai
