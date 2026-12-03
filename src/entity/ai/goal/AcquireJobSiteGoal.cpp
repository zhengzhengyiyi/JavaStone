#include "entity/ai/goal/AcquireJobSiteGoal.h"

#include "entity/PassiveAnimalEntity.h"
#include "entity/ai/AiContext.h"

#include <cmath>

namespace entity::ai {
namespace {

constexpr double SPEED_SCALE = 0.09;
constexpr double ARRIVE_SQ = 2.2 * 2.2;
constexpr double STUCK_DIST_SQ = 0.15 * 0.15;
constexpr int STUCK_TICKS = 40;

} // namespace

AcquireJobSiteGoal::AcquireJobSiteGoal(PassiveAnimalEntity& mob) : mob_(mob) {
    setControls({GoalControl::MOVE, GoalControl::LOOK});
}

bool AcquireJobSiteGoal::canStart() {
    if (!context_ || !context_->villagerNeedsJob || !context_->findJobSite)
        return false;
    if (!context_->villagerNeedsJob(mob_.getId())) return false;
    if (--rescanCooldown_ > 0) return target_.has_value();
    rescanCooldown_ = RESCAN_TICKS;
    target_ = context_->findJobSite(mob_.getX(), mob_.getY(), mob_.getZ(),
                                    SEARCH_RANGE);
    stuckTicks_ = 0;
    lastX_ = mob_.getX();
    lastZ_ = mob_.getZ();
    return target_.has_value();
}

bool AcquireJobSiteGoal::shouldContinue() {
    if (!target_ || !context_ || !context_->claimJobSite) return false;
    const double dx = target_->x - mob_.getX();
    const double dz = target_->z - mob_.getZ();
    const double dy = target_->y - mob_.getY();
    // Keep walking while the site is in range and roughly reachable —
    // pathing is simple steering, so a site on another floor is given up.
    return dx * dx + dz * dz <= SEARCH_RANGE * SEARCH_RANGE &&
           std::abs(dy) <= 6.0;
}

void AcquireJobSiteGoal::start() {}

void AcquireJobSiteGoal::stop() {
    target_.reset();
    mob_.setSteerVelocity(0.0, 0.0);
}

void AcquireJobSiteGoal::tick() {
    if (!target_ || !context_) {
        mob_.setSteerVelocity(0.0, 0.0);
        return;
    }
    const double dx = target_->x - mob_.getX();
    const double dz = target_->z - mob_.getZ();
    const double distSq = dx * dx + dz * dz;

    if (distSq <= ARRIVE_SQ) {
        // Inside claim range: server assigns the profession. If the claim
        // fails (site already taken), re-scan for another one.
        if (context_->claimJobSite &&
            context_->claimJobSite(mob_.getId(), *target_)) {
            mob_.setSteerVelocity(0.0, 0.0);
            target_.reset();
            rescanCooldown_ = RESCAN_TICKS;
            return;
        }
        target_.reset();
        rescanCooldown_ = 0;
        mob_.setSteerVelocity(0.0, 0.0);
        return;
    }

    mob_.setSteerVelocity(dx / std::sqrt(distSq) * SPEED_SCALE,
                          dz / std::sqrt(distSq) * SPEED_SCALE);
    const float desired = static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
    mob_.setRotation(turnTowards(mob_.getYaw(), desired, 20.0f), mob_.getPitch());
    if (target_->y > mob_.getY() + 0.5) mob_.requestJump();

    // Stuck detection: if barely moved for a while, re-scan.
    const double movedSq =
        (mob_.getX() - lastX_) * (mob_.getX() - lastX_) +
        (mob_.getZ() - lastZ_) * (mob_.getZ() - lastZ_);
    if (movedSq < STUCK_DIST_SQ) {
        if (++stuckTicks_ >= STUCK_TICKS) {
            stuckTicks_ = 0;
            target_.reset();
            rescanCooldown_ = 0;
            mob_.setSteerVelocity(0.0, 0.0);
            return;
        }
    } else {
        stuckTicks_ = 0;
        lastX_ = mob_.getX();
        lastZ_ = mob_.getZ();
    }
}

} // namespace entity::ai
