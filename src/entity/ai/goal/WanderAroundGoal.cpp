#include "entity/ai/goal/WanderAroundGoal.h"

#include "entity/PassiveAnimalEntity.h"
#include "entity/ai/TargetFinder.h"

#include <cmath>

namespace entity::ai {
namespace {

// Converts the Java movement-speed attribute (~0.23) into steer velocity;
// the entity merges steer into physics velocity each tick.
constexpr double SPEED_SCALE = 0.15;
constexpr int MAX_RUN_TICKS = 240;
constexpr int MAX_STUCK_TICKS = 80;

} // namespace

WanderAroundGoal::WanderAroundGoal(PassiveAnimalEntity& mob, double speed, int chance)
    : mob_(mob), speed_(speed), chance_(chance) {
    setControls({GoalControl::MOVE});
}

std::optional<Math::Vec3d> WanderAroundGoal::getWanderTarget() {
    if (!context_) return std::nullopt;
    return findTarget(mob_, *context_, 10, 7);
}

bool WanderAroundGoal::canStart() {
    if (!ignoringChance_ && mob_.nextInt(chance_) != 0) return false;
    const auto target = getWanderTarget();
    if (!target) return false;
    targetX_ = target->x;
    targetY_ = target->y;
    targetZ_ = target->z;
    ignoringChance_ = false;
    return true;
}

bool WanderAroundGoal::shouldContinue() {
    return !reached_ && runTicks_ < MAX_RUN_TICKS && stuckTicks_ < MAX_STUCK_TICKS;
}

void WanderAroundGoal::start() {
    runTicks_ = 0;
    stuckTicks_ = 0;
    reached_ = false;
    lastX_ = mob_.getX();
    lastZ_ = mob_.getZ();
}

void WanderAroundGoal::stop() {
    mob_.setSteerVelocity(0.0, 0.0);
}

void WanderAroundGoal::faceTarget(double x, double z) {
    const double dx = x - mob_.getX();
    const double dz = z - mob_.getZ();
    if (dx * dx + dz * dz < 1.0e-4) return;
    const float desired = static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
    mob_.setRotation(turnTowards(mob_.getYaw(), desired, 30.0f), mob_.getPitch());
}

void WanderAroundGoal::steerTowardTarget() {
    const double dx = targetX_ - mob_.getX();
    const double dz = targetZ_ - mob_.getZ();
    const double distance = std::hypot(dx, dz);
    if (distance > 0.3) {
        const double steer = mob_.goalSteerSpeed(speed_, SPEED_SCALE);
        mob_.setSteerVelocity(dx / distance * steer,
                              dz / distance * steer);
        faceTarget(targetX_, targetZ_);
    } else {
        mob_.setSteerVelocity(0.0, 0.0);
    }
}

void WanderAroundGoal::noteProgress() {
    ++runTicks_;
    const double moved = std::hypot(mob_.getX() - lastX_, mob_.getZ() - lastZ_);
    lastX_ = mob_.getX();
    lastZ_ = mob_.getZ();
    if (mob_.isOnGround() && moved < 0.01 &&
        (mob_.getSteerX() != 0.0 || mob_.getSteerZ() != 0.0)) {
        ++stuckTicks_;
        if (stuckTicks_ % 10 == 0) mob_.requestJump();
    } else {
        stuckTicks_ = 0;
    }
}

void WanderAroundGoal::tick() {
    const double dx = targetX_ - mob_.getX();
    const double dy = targetY_ - mob_.getY();
    const double dz = targetZ_ - mob_.getZ();
    if (dx * dx + dz * dz < 0.6 * 0.6 && std::abs(dy) < 1.5) {
        reached_ = true;
        mob_.setSteerVelocity(0.0, 0.0);
        return;
    }
    steerTowardTarget();
    noteProgress();
}

} // namespace entity::ai
