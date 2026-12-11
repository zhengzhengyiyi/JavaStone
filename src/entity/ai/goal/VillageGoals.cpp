#include "entity/ai/goal/VillageGoals.h"

#include "block/Blocks.h"
#include "entity/PassiveAnimalEntity.h"

#include <cmath>

namespace entity::ai {
namespace {

constexpr double SPEED_SCALE = 0.15;
constexpr int MAX_RUN_TICKS = 240;

bool isWoodenDoorId(std::uint16_t id) {
    const auto& def = block::Blocks::fromRawId(id);
    const std::string& name = def.name;
    if (name.size() < 5 ||
        name.compare(name.size() - 5, 5, "_door") != 0 ||
        name == "minecraft:iron_door") return false;
    return !block::Blocks::isDoorOpen(id);
}

} // namespace

GoToVillageGoal::GoToVillageGoal(PassiveAnimalEntity& mob, double speed,
                                 double distance)
    : mob_(mob), speed_(speed), distance_(distance) {
    setControls({GoalControl::MOVE});
}

bool GoToVillageGoal::canStart() {
    if (!context_ || !context_->findJobSite) return false;
    const auto site = context_->findJobSite(mob_.getX(), mob_.getY(),
                                            mob_.getZ(), distance_);
    if (!site) return false;
    const double dx = site->x - mob_.getX();
    const double dy = site->y - mob_.getY();
    const double dz = site->z - mob_.getZ();
    if (dx * dx + dy * dy + dz * dz < 4.0) return false;  // already home
    target_ = *site;
    hasTarget_ = true;
    reached_ = false;
    ticksRunning_ = 0;
    return true;
}

bool GoToVillageGoal::shouldContinue() {
    return hasTarget_ && !reached_ && ticksRunning_ < MAX_RUN_TICKS;
}

void GoToVillageGoal::start() { ticksRunning_ = 0; reached_ = false; }

void GoToVillageGoal::stop() {
    hasTarget_ = false;
    mob_.setSteerVelocity(0.0, 0.0);
}

void GoToVillageGoal::tick() {
    ++ticksRunning_;
    const double dx = target_.x - mob_.getX();
    const double dy = target_.y - mob_.getY();
    const double dz = target_.z - mob_.getZ();
    if (dx * dx + dz * dz < 2.0 && std::abs(dy) < 2.0) {
        reached_ = true;
        mob_.setSteerVelocity(0.0, 0.0);
        return;
    }
    const double dist = std::hypot(dx, dz);
    if (dist > 0.05) {
        mob_.setSteerVelocity(dx / dist * speed_ * SPEED_SCALE, 0.0,
                              dz / dist * speed_ * SPEED_SCALE);
        const float yaw = static_cast<float>(
            std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(turnTowards(mob_.getYaw(), yaw, 30.0f),
                         mob_.getPitch());
    }
    if (mob_.isOnGround()) mob_.requestJump();
}

MoveThroughVillageGoal::MoveThroughVillageGoal(PassiveAnimalEntity& mob,
                                               double speed, int chance,
                                               double radius)
    : mob_(mob), speed_(speed), chance_(chance), radius_(radius) {
    setControls({GoalControl::MOVE});
}

bool MoveThroughVillageGoal::canStart() {
    if (mob_.nextInt(chance_) != 0) return false;
    if (!context_ || !context_->findJobSite) return false;
    const auto site = context_->findJobSite(mob_.getX(), mob_.getY(),
                                            mob_.getZ(), 32.0);
    if (!site) return false;
    anchor_ = *site;
    hasAnchor_ = true;
    // Random point within radius of the village anchor.
    const double angle = mob_.nextFloat() * 2.0 * M_PI;
    const double r = mob_.nextFloat() * radius_;
    target_ = Math::Vec3d{anchor_.x + std::cos(angle) * r,
                          anchor_.y,
                          anchor_.z + std::sin(angle) * r};
    hasTarget_ = true;
    reached_ = false;
    ticksRunning_ = 0;
    return true;
}

bool MoveThroughVillageGoal::shouldContinue() {
    return hasTarget_ && !reached_ && ticksRunning_ < MAX_RUN_TICKS;
}

void MoveThroughVillageGoal::start() { ticksRunning_ = 0; reached_ = false; }

void MoveThroughVillageGoal::stop() {
    hasTarget_ = false;
    hasAnchor_ = false;
    mob_.setSteerVelocity(0.0, 0.0);
}

void MoveThroughVillageGoal::tick() {
    ++ticksRunning_;
    const double dx = target_.x - mob_.getX();
    const double dy = target_.y - mob_.getY();
    const double dz = target_.z - mob_.getZ();
    if (dx * dx + dz * dz < 1.0 && std::abs(dy) < 1.5) {
        reached_ = true;
        mob_.setSteerVelocity(0.0, 0.0);
        return;
    }
    const double dist = std::hypot(dx, dz);
    if (dist > 0.05) {
        mob_.setSteerVelocity(dx / dist * speed_ * SPEED_SCALE, 0.0,
                              dz / dist * speed_ * SPEED_SCALE);
        const float yaw = static_cast<float>(
            std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(turnTowards(mob_.getYaw(), yaw, 30.0f),
                         mob_.getPitch());
    }
    if (mob_.isOnGround()) mob_.requestJump();
}

WanderAroundPointOfInterestGoal::WanderAroundPointOfInterestGoal(
    PassiveAnimalEntity& mob, double speed, int chance, double radius)
    : mob_(mob), speed_(speed), chance_(chance), radius_(radius) {
    setControls({GoalControl::MOVE});
}

bool WanderAroundPointOfInterestGoal::canStart() {
    if (mob_.nextInt(chance_) != 0) return false;
    if (!context_ || !context_->findJobSite) return false;
    const auto site = context_->findJobSite(mob_.getX(), mob_.getY(),
                                            mob_.getZ(), 24.0);
    if (!site) return false;
    const double angle = mob_.nextFloat() * 2.0 * M_PI;
    const double r = 2.0 + mob_.nextFloat() * radius_;
    target_ = Math::Vec3d{site->x + std::cos(angle) * r, site->y,
                          site->z + std::sin(angle) * r};
    hasTarget_ = true;
    reached_ = false;
    ticksRunning_ = 0;
    return true;
}

bool WanderAroundPointOfInterestGoal::shouldContinue() {
    return hasTarget_ && !reached_ && ticksRunning_ < MAX_RUN_TICKS;
}

void WanderAroundPointOfInterestGoal::start() {
    ticksRunning_ = 0;
    reached_ = false;
}

void WanderAroundPointOfInterestGoal::stop() {
    hasTarget_ = false;
    mob_.setSteerVelocity(0.0, 0.0);
}

void WanderAroundPointOfInterestGoal::tick() {
    ++ticksRunning_;
    const double dx = target_.x - mob_.getX();
    const double dy = target_.y - mob_.getY();
    const double dz = target_.z - mob_.getZ();
    if (dx * dx + dz * dz < 0.8 && std::abs(dy) < 1.5) {
        reached_ = true;
        mob_.setSteerVelocity(0.0, 0.0);
        return;
    }
    const double dist = std::hypot(dx, dz);
    if (dist > 0.05) {
        mob_.setSteerVelocity(dx / dist * speed_ * SPEED_SCALE, 0.0,
                              dz / dist * speed_ * SPEED_SCALE);
        const float yaw = static_cast<float>(
            std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(turnTowards(mob_.getYaw(), yaw, 30.0f),
                         mob_.getPitch());
    }
    if (mob_.isOnGround()) mob_.requestJump();
}

BreakDoorGoal::BreakDoorGoal(PassiveAnimalEntity& mob, int breakTime)
    : mob_(mob), breakTime_(breakTime) {
    setControls({GoalControl::MOVE, GoalControl::JUMP});
}

bool BreakDoorGoal::findDoorAhead() {
    if (!context_ || !context_->getBlockId) return false;
    const double yawRad = mob_.getYaw() * (M_PI / 180.0);
    const double fx = -std::sin(yawRad);
    const double fz = std::cos(yawRad);
    const int feetY = static_cast<int>(std::floor(mob_.getY()));
    for (const double dist : {0.7, 1.2}) {
        const int bx = static_cast<int>(std::floor(mob_.getX() + fx * dist));
        const int bz = static_cast<int>(std::floor(mob_.getZ() + fz * dist));
        for (const int dy : {0, 1}) {
            const int y = feetY + dy;
            if (!isWoodenDoorId(context_->getBlockId(bx, y, bz)))
                continue;
            doorX_ = bx;
            doorY_ = y;
            doorZ_ = bz;
            return true;
        }
    }
    return false;
}

bool BreakDoorGoal::canStart() {
    if (!context_ || !context_->mobGriefing || !context_->setBlockId)
        return false;
    return findDoorAhead();
}

bool BreakDoorGoal::shouldContinue() {
    if (!context_ || !context_->mobGriefing || !context_->setBlockId)
        return false;
    // Give up if the door is gone or the mob wandered far from it.
    if (context_->getBlockId &&
        !isWoodenDoorId(context_->getBlockId(doorX_, doorY_, doorZ_))) {
        // The other half may still be a door — check one block down/up.
        bool otherHalf = false;
        for (const int dy : {-1, 1}) {
            if (isWoodenDoorId(
                    context_->getBlockId(doorX_, doorY_ + dy, doorZ_))) {
                otherHalf = true;
                break;
            }
        }
        if (!otherHalf) return false;
    }
    const double dx = doorX_ + 0.5 - mob_.getX();
    const double dz = doorZ_ + 0.5 - mob_.getZ();
    return dx * dx + dz * dz < 9.0;
}

void BreakDoorGoal::start() {
    standingTicks_ = 0;
    mob_.setSteerVelocity(0.0, 0.0);
}

void BreakDoorGoal::stop() { mob_.setSteerVelocity(0.0, 0.0); }

void BreakDoorGoal::tick() {
    const double dx = doorX_ + 0.5 - mob_.getX();
    const double dz = doorZ_ + 0.5 - mob_.getZ();
    const double dist = std::hypot(dx, dz);
    if (dist > 1.2) {
        // Approach the door.
        mob_.setSteerVelocity(dx / dist * 0.2 * SPEED_SCALE, 0.0,
                              dz / dist * 0.2 * SPEED_SCALE);
        const float yaw = static_cast<float>(
            std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(turnTowards(mob_.getYaw(), yaw, 30.0f),
                         mob_.getPitch());
        if (mob_.isOnGround()) mob_.requestJump();
        return;
    }
    mob_.setSteerVelocity(0.0, 0.0);
    if (++standingTicks_ >= breakTime_) {
        // Break both halves of the door.
        for (const int dy : {0, 1, -1}) {
            const int y = doorY_ + dy;
            if (isWoodenDoorId(context_->getBlockId(doorX_, y, doorZ_))) {
                context_->setBlockId(doorX_, y, doorZ_,
                                     static_cast<std::uint16_t>(0));
            }
        }
        standingTicks_ = -100000;  // done; shouldContinue will drop it
    }
}

} // namespace entity::ai
