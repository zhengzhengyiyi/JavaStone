#include "entity/ai/goal/AvoidSunlightGoal.h"

#include "entity/PassiveAnimalEntity.h"
#include "util/math/Box.h"

#include <cmath>

namespace entity::ai {
namespace {

// Same steer scaling as WanderAroundGoal (Java speed attr -> b/tick).
constexpr double SPEED_SCALE = 0.15;
// Java navigation tries nearby positions for shade; our candidates span
// ±8 horizontally and -2/+3 vertically.
constexpr int HORIZONTAL_RANGE = 8;
constexpr int VERTICAL_DOWN = 2;
constexpr int VERTICAL_UP = 3;
constexpr int SHADE_TRIES = 12;
constexpr int REPICK_TICKS = 20;

} // namespace

AvoidSunlightGoal::AvoidSunlightGoal(PassiveAnimalEntity& mob, double speed)
    : mob_(mob), speed_(speed) {
    setControls({GoalControl::MOVE});
}

bool AvoidSunlightGoal::exposed() const {
    if (!context_ || !context_->exposedToDaylight) return false;
    return context_->exposedToDaylight(mob_.getX(), mob_.getY(), mob_.getZ());
}

bool AvoidSunlightGoal::findShadeTarget() {
    if (!context_ || !context_->exposedToDaylight) return false;
    for (int i = 0; i < SHADE_TRIES; ++i) {
        const double cx = mob_.getX() + mob_.nextInt(2 * HORIZONTAL_RANGE + 1) -
                          HORIZONTAL_RANGE;
        const double cz = mob_.getZ() + mob_.nextInt(2 * HORIZONTAL_RANGE + 1) -
                          HORIZONTAL_RANGE;
        const double cy = mob_.getY() + mob_.nextInt(VERTICAL_DOWN + VERTICAL_UP + 1) -
                          VERTICAL_DOWN;
        if (context_->exposedToDaylight(cx, cy, cz)) continue;
        // Don't path into solid ground: the candidate's body box must be
        // collision-free when the hook is available.
        if (context_->collides) {
            const Math::Box body(cx - 0.3, cy, cz - 0.3, cx + 0.3,
                                 cy + mob_.getHeight(), cz + 0.3);
            if (context_->collides(body)) continue;
        }
        targetX_ = cx;
        targetY_ = cy;
        targetZ_ = cz;
        return true;
    }
    return false;
}

bool AvoidSunlightGoal::canStart() { return exposed(); }

bool AvoidSunlightGoal::shouldContinue() { return exposed(); }

void AvoidSunlightGoal::start() {
    hasTarget_ = findShadeTarget();
    repickTicks_ = 0;
}

void AvoidSunlightGoal::stop() {
    mob_.setSteerVelocity(0.0, 0.0);
    hasTarget_ = false;
}

void AvoidSunlightGoal::steerTowardTarget() {
    const double dx = targetX_ - mob_.getX();
    const double dz = targetZ_ - mob_.getZ();
    if (dx * dx + dz * dz < 1.5 * 1.5) {
        hasTarget_ = false;
        return;
    }
    const double distance = std::hypot(dx, dz);
    if (distance > 0.3) {
        const double steer = mob_.goalSteerSpeed(speed_, SPEED_SCALE);
        mob_.setSteerVelocity(dx / distance * steer,
                              dz / distance * steer);
        const float desired =
            static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(turnTowards(mob_.getYaw(), desired, 30.0f),
                         mob_.getPitch());
    }
}

void AvoidSunlightGoal::tick() {
    if (++repickTicks_ >= REPICK_TICKS || !hasTarget_) {
        repickTicks_ = 0;
        hasTarget_ = findShadeTarget();
    }
    if (hasTarget_) {
        steerTowardTarget();
    } else {
        mob_.setSteerVelocity(0.0, 0.0);
    }
}

} // namespace entity::ai
