#include "entity/ai/goal/LookAtEntityGoal.h"

#include "entity/PassiveAnimalEntity.h"

#include <cmath>

namespace entity::ai {
namespace {

void lookAt(PassiveAnimalEntity& mob, double x, double y, double z) {
    const Math::Box bounds = mob.getBoundingBox();
    const double eyeY = mob.getY() + (bounds.y2 - bounds.y1) * 0.85;
    const double dx = x - mob.getX();
    const double dy = y - eyeY;
    const double dz = z - mob.getZ();
    const double horizontal = std::hypot(dx, dz);
    if (horizontal < 1.0e-4 && std::abs(dy) < 1.0e-4) return;
    const float desiredYaw = static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
    // Positive pitch looks down (matches the player look convention).
    const float desiredPitch = static_cast<float>(-std::atan2(dy, horizontal) * 180.0 / M_PI);
    mob.setRotation(turnTowards(mob.getYaw(), desiredYaw, 20.0f),
                     turnTowards(mob.getPitch(), desiredPitch, 20.0f));
}

} // namespace

LookAtEntityGoal::LookAtEntityGoal(PassiveAnimalEntity& mob, float range, float chance)
    : mob_(mob), range_(range), chance_(chance) {
    setControls({GoalControl::LOOK});
}

bool LookAtEntityGoal::canStart() {
    if (mob_.nextFloat() >= chance_) return false;
    if (!context_ || !context_->nearestPlayer) {
        target_.reset();
        return false;
    }
    const auto player = context_->nearestPlayer();
    if (!player) {
        target_.reset();
        return false;
    }
    const double dx = player->x - mob_.getX();
    const double dy = player->y - mob_.getY();
    const double dz = player->z - mob_.getZ();
    if (dx * dx + dy * dy + dz * dz > static_cast<double>(range_) * range_) {
        target_.reset();
        return false;
    }
    target_ = *player;
    return true;
}

bool LookAtEntityGoal::shouldContinue() {
    if (!target_ || lookTime_ <= 0) return false;
    if (!context_ || !context_->nearestPlayer) return false;
    const auto player = context_->nearestPlayer();
    if (!player) return false;
    const double dx = player->x - mob_.getX();
    const double dy = player->y - mob_.getY();
    const double dz = player->z - mob_.getZ();
    if (dx * dx + dy * dy + dz * dz > static_cast<double>(range_) * range_ * 1.2) {
        return false;
    }
    target_ = *player;
    return true;
}

void LookAtEntityGoal::start() {
    lookTime_ = 40 + mob_.nextInt(40);
}

void LookAtEntityGoal::stop() {
    target_.reset();
}

void LookAtEntityGoal::tick() {
    if (target_) {
        // Approximate the player's eye height.
        lookAt(mob_, target_->x, target_->y + 1.62, target_->z);
    }
    --lookTime_;
}

} // namespace entity::ai
