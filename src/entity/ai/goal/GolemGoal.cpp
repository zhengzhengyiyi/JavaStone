#include "entity/ai/goal/GolemGoal.h"

#include "entity/PassiveAnimalEntity.h"
#include "entity/ai/AiContext.h"

#include <cmath>

namespace entity::ai {
namespace {

constexpr double SPEED_SCALE = 0.12;
constexpr double TARGET_RANGE = 16.0;
constexpr double GIVE_UP_RANGE = 24.0;
constexpr double ATTACK_RANGE = 2.6;
constexpr int RETARGET_TICKS = 10;
constexpr int ATTACK_COOLDOWN_TICKS = 20;
constexpr float ATTACK_DAMAGE = 7.0f; // Java iron golem melee

} // namespace

GolemGoal::GolemGoal(PassiveAnimalEntity& mob) : mob_(mob) {
    setControls({GoalControl::MOVE, GoalControl::LOOK});
}

bool GolemGoal::canStart() {
    if (!context_ || !context_->nearestHostile) return false;
    const auto target = context_->nearestHostile(
        TARGET_RANGE, mob_.getX(), mob_.getY(), mob_.getZ());
    if (!target) return false;
    targetId_ = target->first;
    targetPos_ = target->second;
    return true;
}

bool GolemGoal::shouldContinue() {
    if (targetId_ < 0 || !context_ || !context_->nearestHostile) return false;
    const double dx = targetPos_.x - mob_.getX();
    const double dy = targetPos_.y - mob_.getY();
    const double dz = targetPos_.z - mob_.getZ();
    return dx * dx + dy * dy + dz * dz <= GIVE_UP_RANGE * GIVE_UP_RANGE;
}

void GolemGoal::start() {
    attackCooldown_ = 0;
    retargetCooldown_ = 0;
}

void GolemGoal::stop() {
    targetId_ = -1;
    mob_.setSteerVelocity(0.0, 0.0);
}

void GolemGoal::tick() {
    if (!context_) return;
    // Periodically re-acquire: the target may die or a closer hostile
    // may wander in (Java's NearestAttackableTargetGoal does the same).
    if (--retargetCooldown_ <= 0) {
        retargetCooldown_ = RETARGET_TICKS;
        if (context_->nearestHostile) {
            const auto target = context_->nearestHostile(
                TARGET_RANGE, mob_.getX(), mob_.getY(), mob_.getZ());
            if (target) {
                targetId_ = target->first;
                targetPos_ = target->second;
            }
        }
    }
    if (targetId_ < 0) {
        mob_.setSteerVelocity(0.0, 0.0);
        return;
    }

    const double dx = targetPos_.x - mob_.getX();
    const double dz = targetPos_.z - mob_.getZ();
    const double distSq = dx * dx + dz * dz;
    const double dist = std::sqrt(distSq);

    if (dist > ATTACK_RANGE) {
        mob_.setSteerVelocity(dx / dist * SPEED_SCALE,
                              dz / dist * SPEED_SCALE);
        // Face the target like Java's look control.
        const float desired = static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(turnTowards(mob_.getYaw(), desired, 20.0f), mob_.getPitch());
        if (targetPos_.y > mob_.getY() + 1.0) mob_.requestJump();
    } else {
        mob_.setSteerVelocity(0.0, 0.0);
        mob_.setRotation(turnTowards(mob_.getYaw(),
            static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI), 30.0f),
            mob_.getPitch());
        if (attackCooldown_ <= 0 && context_->damageEntity) {
            context_->damageEntity(targetId_, ATTACK_DAMAGE);
            attackCooldown_ = ATTACK_COOLDOWN_TICKS;
        }
    }
    if (attackCooldown_ > 0) --attackCooldown_;
}

} // namespace entity::ai
