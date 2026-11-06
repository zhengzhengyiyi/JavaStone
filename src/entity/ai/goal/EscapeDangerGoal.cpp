#include "entity/ai/goal/EscapeDangerGoal.h"

#include "entity/PassiveAnimalEntity.h"
#include "entity/ai/TargetFinder.h"

#include <cmath>

namespace entity::ai {

EscapeDangerGoal::EscapeDangerGoal(PassiveAnimalEntity& mob, double speed)
    : WanderAroundGoal(mob, speed, 1) {}

bool EscapeDangerGoal::canStart() {
    if (mob_.getFleeTime() <= 0) return false;
    const auto target = getWanderTarget();
    if (!target) return false;
    targetX_ = target->x;
    targetY_ = target->y;
    targetZ_ = target->z;
    return true;
}

void EscapeDangerGoal::start() {
    WanderAroundGoal::start();
}

std::optional<Math::Vec3d> EscapeDangerGoal::getWanderTarget() {
    if (!context_) return std::nullopt;
    // Flee directly away from the attacker, biased by TargetFinder-style
    // scatter so the mob does not run in a perfectly straight line.
    double dirX = 0.0;
    double dirZ = 0.0;
    mob_.getFleeDirection(dirX, dirZ);
    if (dirX == 0.0 && dirZ == 0.0) {
        if (auto fallback = findTarget(mob_, *context_, 5, 4)) return fallback;
        return std::nullopt;
    }
    const double spread = (mob_.nextFloat() * 2.0f - 1.0f) * 0.6;
    const double cosS = std::cos(spread);
    const double sinS = std::sin(spread);
    const double fx = dirX * cosS - dirZ * sinS;
    const double fz = dirX * sinS + dirZ * cosS;
    const double distance = 6.0 + mob_.nextFloat() * 4.0;
    const Math::Vec3d candidate(mob_.getX() + fx * distance,
                                mob_.getY(),
                                mob_.getZ() + fz * distance);
    const Math::Box bounds = mob_.getBoundingBox();
    if (isValidPosition(*context_, candidate.x, candidate.y, candidate.z,
                        bounds.x2 - bounds.x1, bounds.y2 - bounds.y1, true)) {
        return candidate;
    }
    if (auto fallback = findTarget(mob_, *context_, 5, 4)) return fallback;
    return std::nullopt;
}

} // namespace entity::ai
