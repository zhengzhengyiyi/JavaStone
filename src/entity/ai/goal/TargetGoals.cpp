#include "entity/ai/goal/TargetGoals.h"

#include "entity/PassiveAnimalEntity.h"

#include <cmath>

namespace entity::ai {
namespace {

constexpr double SPEED_SCALE = 0.15;
constexpr double MAX_CHASE_DIST_SQ = 32.0 * 32.0;

} // namespace

TrackTargetGoal::TrackTargetGoal(
    PassiveAnimalEntity& mob,
    std::function<std::optional<Math::Vec3d>()> targetProvider,
    bool checkVisibility, double followRange)
    : mob_(mob), targetProvider_(std::move(targetProvider)),
      checkVisibility_(checkVisibility), followRange_(followRange) {}

bool TrackTargetGoal::refreshTarget() {
    if (!targetProvider_) return false;
    const auto pos = targetProvider_();
    if (!pos) return false;
    targetPos_ = *pos;
    hasTarget_ = true;
    return true;
}

bool TrackTargetGoal::shouldContinue() {
    if (!hasTarget_) return false;
    if (!refreshTarget()) {
        hasTarget_ = false;
        return false;
    }
    const double dx = targetPos_.x - mob_.getX();
    const double dy = targetPos_.y - mob_.getY();
    const double dz = targetPos_.z - mob_.getZ();
    if (dx * dx + dy * dy + dz * dz > followRange_ * followRange_)
        return false;
    if (checkVisibility_ && context_ && context_->hasLineOfSight) {
        const Math::Vec3d eye{mob_.getX(), mob_.getY() + 1.5, mob_.getZ()};
        const Math::Vec3d tgt{targetPos_.x, targetPos_.y + 1.0,
                              targetPos_.z};
        if (context_->hasLineOfSight(eye, tgt)) {
            timeWithoutVisibility_ = 0;
        } else if (++timeWithoutVisibility_ > maxTimeWithoutVisibility_) {
            return false;
        }
    }
    return true;
}

void TrackTargetGoal::start() {
    timeWithoutVisibility_ = 0;
    hasTarget_ = false;
    refreshTarget();
}

void TrackTargetGoal::stop() {
    hasTarget_ = false;
}

FollowTargetGoal::FollowTargetGoal(
    PassiveAnimalEntity& mob,
    std::function<std::optional<Math::Vec3d>()> findTarget,
    int reciprocalChance, bool checkVisibility, double followRange,
    double speed)
    : TrackTargetGoal(mob, std::move(findTarget), checkVisibility,
                      followRange),
      reciprocalChance_(reciprocalChance), speed_(speed) {
    setControls({GoalControl::MOVE, GoalControl::TARGET});
}

bool FollowTargetGoal::canStart() {
    if (reciprocalChance_ > 0 && mob_.nextInt(reciprocalChance_) != 0)
        return false;
    return refreshTarget();
}

bool FollowTargetGoal::shouldContinue() {
    return TrackTargetGoal::shouldContinue();
}

void FollowTargetGoal::start() {
    TrackTargetGoal::start();
    // Face the target immediately (Java sets mob.target here).
    const double dx = targetPos_.x - mob_.getX();
    const double dz = targetPos_.z - mob_.getZ();
    if (dx * dx + dz * dz > 1.0e-4) {
        const float yaw =
            static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(turnTowards(mob_.getYaw(), yaw, 30.0f),
                         mob_.getPitch());
    }
}

void FollowTargetGoal::stop() { TrackTargetGoal::stop(); }

void FollowTargetGoal::tick() {
    if (!hasTarget_) return;
    const double dx = targetPos_.x - mob_.getX();
    const double dz = targetPos_.z - mob_.getZ();
    const double distSq = dx * dx + dz * dz;
    if (distSq > MAX_CHASE_DIST_SQ) return;
    const double dist = std::sqrt(distSq);
    if (dist > 0.05) {
        const double steer = mob_.goalSteerSpeed(speed_, SPEED_SCALE);
        mob_.setSteerVelocity(dx / dist * steer, 0.0,
                              dz / dist * steer);
        const float yaw =
            static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(turnTowards(mob_.getYaw(), yaw, 30.0f),
                         mob_.getPitch());
    } else {
        mob_.setSteerVelocity(0.0, 0.0);
    }
}

RevengeGoal::RevengeGoal(PassiveAnimalEntity& mob, double speed,
                         double reach, float damage)
    : mob_(mob), speed_(speed), reach_(reach), damage_(damage) {
    setControls({GoalControl::MOVE, GoalControl::TARGET});
}

bool RevengeGoal::canStart() {
    // Java gates on lastAttackedTime changing; fleeTime_ > 0 is our
    // "damaged within the last 60 ticks" provoked flag.
    return mob_.getFleeTime() > 0 && context_ && context_->nearestPlayer;
}

bool RevengeGoal::shouldContinue() {
    return mob_.getFleeTime() > 0 && context_ && context_->nearestPlayer &&
           context_->nearestPlayer().has_value();
}

void RevengeGoal::start() {
    attackCooldown_ = 0.0;
    mob_.setSteerVelocity(0.0, 0.0);
}

void RevengeGoal::stop() { mob_.setSteerVelocity(0.0, 0.0); }

void RevengeGoal::tick() {
    if (!context_ || !context_->nearestPlayer) return;
    const auto player = context_->nearestPlayer();
    if (!player) return;
    const double dx = player->x - mob_.getX();
    const double dy = player->y - mob_.getY();
    const double dz = player->z - mob_.getZ();
    const double distSq = dx * dx + dy * dy + dz * dz;
    if (distSq > MAX_CHASE_DIST_SQ) return;
    const double dist = std::sqrt(distSq);
    const float yaw =
        static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
    mob_.setRotation(turnTowards(mob_.getYaw(), yaw, 30.0f),
                     mob_.getPitch());
    if (dist > reach_) {
        const double steer = mob_.goalSteerSpeed(speed_, SPEED_SCALE);
        mob_.setSteerVelocity(dx / dist * steer, 0.0,
                              dz / dist * steer);
    } else {
        mob_.setSteerVelocity(0.0, 0.0);
        if (context_->hurtPlayer && attackCooldown_ <= 0.0) {
            context_->hurtPlayer(damage_, -1,
                                 mob_.getX() + dx * 0.5,
                                 mob_.getZ() + dz * 0.5);
            attackCooldown_ = 20.0;
        }
    }
    if (attackCooldown_ > 0.0) attackCooldown_ -= 1.0;
    if (mob_.isOnGround() && dist > reach_ * 1.5) mob_.requestJump();
}

TrackIronGolemTargetGoal::TrackIronGolemTargetGoal(PassiveAnimalEntity& mob,
                                                   double range)
    : mob_(mob), range_(range) {
    setControls({GoalControl::TARGET});
}

bool TrackIronGolemTargetGoal::canStart() {
    if (!context_ || !context_->nearestHostile) return false;
    const auto hostile = context_->nearestHostile(
        mob_.getX(), mob_.getY(), mob_.getZ(), range_);
    if (!hostile) return false;
    targetPos_ = hostile->second;
    hasTarget_ = true;
    return true;
}

bool TrackIronGolemTargetGoal::shouldContinue() {
    if (!context_ || !context_->nearestHostile || !hasTarget_) return false;
    const auto hostile = context_->nearestHostile(
        mob_.getX(), mob_.getY(), mob_.getZ(), range_);
    if (!hostile) return false;
    targetPos_ = hostile->second;
    return true;
}

void TrackIronGolemTargetGoal::stop() {
    hasTarget_ = false;
    mob_.setSteerVelocity(0.0, 0.0);
}

void TrackIronGolemTargetGoal::tick() {
    if (!hasTarget_) return;
    const double dx = targetPos_.x - mob_.getX();
    const double dz = targetPos_.z - mob_.getZ();
    if (dx * dx + dz * dz > 1.0e-4) {
        const float yaw =
            static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(turnTowards(mob_.getYaw(), yaw, 30.0f),
                         mob_.getPitch());
    }
}

IronGolemLookGoal::IronGolemLookGoal(PassiveAnimalEntity& mob, double range)
    : mob_(mob), range_(range) {
    setControls({GoalControl::LOOK});
}

void IronGolemLookGoal::tick() {
    if (context_ && context_->nearestHostile) {
        if (const auto hostile = context_->nearestHostile(
                mob_.getX(), mob_.getY(), mob_.getZ(), range_)) {
            const double dx = hostile->second.x - mob_.getX();
            const double dz = hostile->second.z - mob_.getZ();
            const double dy = hostile->second.y - mob_.getY();
            if (dx * dx + dz * dz > 1.0e-4) {
                const float yaw = static_cast<float>(
                    std::atan2(-dx, dz) * 180.0 / M_PI);
                const float pitch = static_cast<float>(
                    std::atan2(-dy, std::hypot(dx, dz)) * 180.0 / M_PI);
                mob_.setRotation(
                    turnTowards(mob_.getYaw(), yaw, 30.0f),
                    turnTowards(mob_.getPitch(), pitch, 30.0f));
                return;
            }
        }
    }
    // No hostile: face the nearest player like LookAtEntityGoal.
    if (context_ && context_->nearestPlayer) {
        if (const auto player = context_->nearestPlayer()) {
            const double dx = player->x - mob_.getX();
            const double dz = player->z - mob_.getZ();
            if (dx * dx + dz * dz < range_ * range_ &&
                dx * dx + dz * dz > 1.0e-4) {
                const float yaw = static_cast<float>(
                    std::atan2(-dx, dz) * 180.0 / M_PI);
                mob_.setRotation(
                    turnTowards(mob_.getYaw(), yaw, 30.0f),
                    mob_.getPitch());
            }
        }
    }
}

} // namespace entity::ai
