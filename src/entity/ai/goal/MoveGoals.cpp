#include "entity/ai/goal/MoveGoals.h"

#include "block/Blocks.h"
#include "entity/PassiveAnimalEntity.h"
#include "entity/ai/TargetFinder.h"

#include <cmath>

namespace entity::ai {
namespace {

constexpr double SPEED_SCALE = 0.15;
// Java BreatheAirGoal starts at getAir() < 140; air refills at ~4/tick
// while eyes are out of water from a max of 300.
constexpr int SUBMERGED_TICKS_TO_SURFACE = 160;
constexpr int MAX_RUN_TICKS = 240;
constexpr int MAX_STUCK_TICKS = 80;

bool isWaterBlockId(std::uint16_t id) {
    const auto& name = block::Blocks::fromRawId(id).name;
    return name.find("water") != std::string::npos ||
           name.find("bubble_column") != std::string::npos;
}

} // namespace

MoveToTargetPosGoal::MoveToTargetPosGoal(PassiveAnimalEntity& mob,
                                         double speed, double arriveDist)
    : mob_(mob), speed_(speed), arriveDist_(arriveDist) {
    setControls({GoalControl::MOVE});
}

bool MoveToTargetPosGoal::canStart() { return hasTarget_; }

bool MoveToTargetPosGoal::shouldContinue() {
    return hasTarget_ && !reached_ && ticksRunning_ < MAX_RUN_TICKS;
}

void MoveToTargetPosGoal::start() {
    ticksRunning_ = 0;
    reached_ = false;
}

void MoveToTargetPosGoal::stop() {
    mob_.setSteerVelocity(0.0, 0.0);
    hasTarget_ = false;
}

void MoveToTargetPosGoal::faceTarget(double x, double z) {
    const double dx = x - mob_.getX();
    const double dz = z - mob_.getZ();
    if (dx * dx + dz * dz < 1.0e-4) return;
    const float desired =
        static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
    mob_.setRotation(turnTowards(mob_.getYaw(), desired, 30.0f),
                     mob_.getPitch());
}

void MoveToTargetPosGoal::steerToward(double speed) {
    const double dx = targetX_ - mob_.getX();
    const double dz = targetZ_ - mob_.getZ();
    const double distance = std::hypot(dx, dz);
    if (distance > 0.05) {
        const double steer = mob_.goalSteerSpeed(speed, SPEED_SCALE);
        mob_.setSteerVelocity(dx / distance * steer,
                              dz / distance * steer);
        faceTarget(targetX_, targetZ_);
    }
}

void MoveToTargetPosGoal::tick() {
    ++ticksRunning_;
    const double dx = targetX_ - mob_.getX();
    const double dy = targetY_ - mob_.getY();
    const double dz = targetZ_ - mob_.getZ();
    if (dx * dx + dz * dz < arriveDist_ * arriveDist_ &&
        std::abs(dy) < 1.5) {
        reached_ = true;
        mob_.setSteerVelocity(0.0, 0.0);
        return;
    }
    steerToward(speed_);
}

GoToWalkTargetGoal::GoToWalkTargetGoal(PassiveAnimalEntity& mob, double speed,
                                       int chance, double distance)
    : MoveToTargetPosGoal(mob, speed), chance_(chance), distance_(distance) {}

bool GoToWalkTargetGoal::canStart() {
    if (!context_ || !context_->findJobSite) return false;
    if (mob_.nextInt(chance_) != 0) return false;
    const auto site = context_->findJobSite(mob_.getX(), mob_.getY(),
                                            mob_.getZ(), distance_);
    if (!site) return false;
    setTarget(site->x, site->y, site->z);
    return true;
}

void GoToWalkTargetGoal::stop() {
    MoveToTargetPosGoal::stop();
    if (context_ && context_->findJobSite) {
        // Re-anchor: Java clears the walk target when the goal ends.
    }
}

GoToEntityGoal::GoToEntityGoal(
    PassiveAnimalEntity& mob, double speed, double distance,
    std::function<std::optional<Math::Vec3d>()> posProvider,
    double arriveDist)
    : MoveToTargetPosGoal(mob, speed, arriveDist),
      distance_(distance), posProvider_(std::move(posProvider)) {}

bool GoToEntityGoal::canStart() {
    if (!posProvider_) return false;
    const auto pos = posProvider_();
    if (!pos) return false;
    const double dx = pos->x - mob_.getX();
    const double dy = pos->y - mob_.getY();
    const double dz = pos->z - mob_.getZ();
    if (dx * dx + dy * dy + dz * dz > distance_ * distance_) return false;
    setTarget(pos->x, pos->y, pos->z);
    return true;
}

bool GoToEntityGoal::shouldContinue() {
    return MoveToTargetPosGoal::shouldContinue() && posProvider_ &&
           posProvider_().has_value();
}

void GoToEntityGoal::tick() {
    if (posProvider_) {
        if (const auto pos = posProvider_()) {
            targetX_ = pos->x;
            targetY_ = pos->y;
            targetZ_ = pos->z;
        }
    }
    MoveToTargetPosGoal::tick();
}

GoToEntityTargetGoal::GoToEntityTargetGoal(
    PassiveAnimalEntity& mob, double speed, double distance,
    std::function<std::optional<Math::Vec3d>()> posProvider,
    double arriveDist)
    : MoveToTargetPosGoal(mob, speed, arriveDist),
      distance_(distance), posProvider_(std::move(posProvider)) {}

bool GoToEntityTargetGoal::canStart() {
    if (!posProvider_) return false;
    const auto pos = posProvider_();
    if (!pos) return false;
    setTarget(pos->x, pos->y, pos->z);
    return true;
}

bool GoToEntityTargetGoal::shouldContinue() {
    return MoveToTargetPosGoal::shouldContinue() && posProvider_ &&
           posProvider_().has_value();
}

void GoToEntityTargetGoal::tick() {
    if (posProvider_) {
        if (const auto pos = posProvider_()) {
            targetX_ = pos->x;
            targetY_ = pos->y;
            targetZ_ = pos->z;
        }
    }
    MoveToTargetPosGoal::tick();
}

MoveIntoWaterGoal::MoveIntoWaterGoal(PassiveAnimalEntity& mob) : mob_(mob) {
    setControls({GoalControl::MOVE});
}

bool MoveIntoWaterGoal::canStart() {
    if (!context_ || !context_->getBlockId) return false;
    if (!mob_.isOnGround() || mob_.isInWater()) return false;
    // Java scans a 5x3x5 box at feet level for water.
    const int bx = static_cast<int>(std::floor(mob_.getX()));
    const int by = static_cast<int>(std::floor(mob_.getY()));
    const int bz = static_cast<int>(std::floor(mob_.getZ()));
    for (int dx = -2; dx <= 2; ++dx)
        for (int dy = -2; dy <= 0; ++dy)
            for (int dz = -2; dz <= 2; ++dz) {
                if (!isWaterBlockId(
                        context_->getBlockId(bx + dx, by + dy, bz + dz)))
                    continue;
                targetX_ = bx + dx + 0.5;
                targetZ_ = bz + dz + 0.5;
                hasTarget_ = true;
                return true;
            }
    return false;
}

bool MoveIntoWaterGoal::shouldContinue() {
    return hasTarget_ && !mob_.isInWater();
}

void MoveIntoWaterGoal::start() { hasTarget_ = true; }

void MoveIntoWaterGoal::stop() {
    hasTarget_ = false;
    mob_.setSteerVelocity(0.0, 0.0);
}

void MoveIntoWaterGoal::tick() {
    const double dx = targetX_ - mob_.getX();
    const double dz = targetZ_ - mob_.getZ();
    const double dist = std::hypot(dx, dz);
    if (dist < 0.3) {
        mob_.setSteerVelocity(0.0, 0.0);
        return;
    }
    mob_.setSteerVelocity(dx / dist * 0.2 * SPEED_SCALE, 0.0,
                          dz / dist * 0.2 * SPEED_SCALE);
    const float yaw =
        static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
    mob_.setRotation(turnTowards(mob_.getYaw(), yaw, 30.0f),
                     mob_.getPitch());
}

SwimAroundGoal::SwimAroundGoal(PassiveAnimalEntity& mob, double speed,
                               int chance)
    : WanderAroundGoal(mob, speed, chance) {}

std::optional<Math::Vec3d> SwimAroundGoal::getWanderTarget() {
    if (!context_) return std::nullopt;
    for (int i = 0; i < 10; ++i) {
        const auto target = findTarget(mob_, *context_, 10, 7);
        if (!target) return std::nullopt;
        const auto id = context_->getBlockId(
            static_cast<int>(std::floor(target->x)),
            static_cast<int>(std::floor(target->y)),
            static_cast<int>(std::floor(target->z)));
        if (context_->getBlockId && isWaterBlockId(id)) return target;
    }
    return std::nullopt;
}

BreatheAirGoal::BreatheAirGoal(PassiveAnimalEntity& mob) : mob_(mob) {
    setControls({GoalControl::MOVE, GoalControl::LOOK});
}

bool BreatheAirGoal::eyesInWater() const {
    if (!context_ || !context_->getBlockId) return false;
    const int bx = static_cast<int>(std::floor(mob_.getX()));
    const int by = static_cast<int>(std::floor(mob_.getY() + 1.5));
    const int bz = static_cast<int>(std::floor(mob_.getZ()));
    return isWaterBlockId(context_->getBlockId(bx, by, bz));
}

bool BreatheAirGoal::canStart() {
    if (eyesInWater()) {
        ++submergedTicks_;
    } else {
        submergedTicks_ = 0;
    }
    return submergedTicks_ > SUBMERGED_TICKS_TO_SURFACE;
}

bool BreatheAirGoal::shouldContinue() {
    // Keep surfacing while the eyes are still in water; once the mob
    // breaches, the air counter resets via canStart on the next scan.
    return eyesInWater() && submergedTicks_ > SUBMERGED_TICKS_TO_SURFACE;
}

void BreatheAirGoal::start() { moveToAir(); }

void BreatheAirGoal::moveToAir() {
    if (!context_ || !context_->getBlockId) return;
    const int bx = static_cast<int>(std::floor(mob_.getX()));
    const int by = static_cast<int>(std::floor(mob_.getY()));
    const int bz = static_cast<int>(std::floor(mob_.getZ()));
    for (int dy = 0; dy <= 8; ++dy)
        for (int dx = -1; dx <= 1; ++dx)
            for (int dz = -1; dz <= 1; ++dz) {
                const auto id = context_->getBlockId(bx + dx, by + dy,
                                                     bz + dz);
                if (isWaterBlockId(id)) continue;
                mob_.setSteerVelocity(
                    (bx + dx + 0.5 - mob_.getX()) * 0.03, 0.0,
                    (bz + dz + 0.5 - mob_.getZ()) * 0.03);
                mob_.setSwimSteerY(0.15);
                return;
            }
    // No air found in the probe box — swim straight up.
    mob_.setSwimSteerY(0.2);
}

void BreatheAirGoal::tick() {
    moveToAir();
    if (mob_.isInWater()) mob_.setSwimSteerY(0.2);
}

DolphinJumpGoal::DolphinJumpGoal(PassiveAnimalEntity& mob, double chance)
    : mob_(mob), chance_(chance) {
    setControls({GoalControl::JUMP, GoalControl::MOVE});
}

bool DolphinJumpGoal::canStart() {
    if (!mob_.isInWater() || mob_.nextInt(static_cast<int>(chance_)) != 0)
        return false;
    // Only near the surface — check two blocks up is air-ish (not water).
    if (!context_ || !context_->getBlockId) return false;
    const int bx = static_cast<int>(std::floor(mob_.getX()));
    const int by = static_cast<int>(std::floor(mob_.getY()));
    const int bz = static_cast<int>(std::floor(mob_.getZ()));
    return !isWaterBlockId(context_->getBlockId(bx, by + 2, bz));
}

void DolphinJumpGoal::start() {
    runTicks_ = 0;
    mob_.setSwimSteerY(0.3);
    mob_.requestJumpPower(0.6);
}

bool DolphinJumpGoal::shouldContinue() {
    return runTicks_++ < 10 && mob_.isInWater();
}

void DolphinJumpGoal::tick() {
    mob_.setSwimSteerY(0.3);
    mob_.requestJump();
}

DiveJumpingGoal::DiveJumpingGoal(PassiveAnimalEntity& mob) : mob_(mob) {
    setControls({GoalControl::MOVE});
}

bool DiveJumpingGoal::canStart() {
    return mob_.isInWater() && !mob_.isOnGround();
}

void DiveJumpingGoal::tick() {
    // Steep dive: strong downward swim steer while submerged and airborne.
    mob_.setSwimSteerY(-0.3);
    mob_.setSteerVelocity(mob_.getSteerX(), mob_.getSteerZ());
}

} // namespace entity::ai
