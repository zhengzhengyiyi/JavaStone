#include "entity/ai/goal/TemptGoal.h"

#include "entity/PassiveAnimalEntity.h"

#include <cmath>

namespace entity::ai {
namespace {

// Java TemptGoal.TEMPTING_ENTITY_PREDICATE baseMaxDistance(10).
constexpr double MAX_DISTANCE_SQ = 10.0 * 10.0;
// Java shouldContinue scare radius (squaredDistanceTo < 36).
constexpr double SCARE_DISTANCE_SQ = 6.0 * 6.0;
// Same steer scaling as WanderAroundGoal (Java speed attr -> b/tick).
constexpr double SPEED_SCALE = 0.15;

} // namespace

TemptGoal::TemptGoal(PassiveAnimalEntity& mob, double speed,
                     std::unordered_set<std::string> food,
                     bool canBeScared)
    : mob_(mob), speed_(speed), food_(food), canBeScared_(canBeScared) {
    setControls({GoalControl::MOVE, GoalControl::LOOK});
}

bool TemptGoal::canStart() {
    if (cooldown_ > 0) {
        --cooldown_;
        return false;
    }
    if (!context_ || !context_->nearestPlayer) return false;
    const auto player = context_->nearestPlayer();
    if (!player) return false;
    const double dx = player->x - mob_.getX();
    const double dy = player->y - mob_.getY();
    const double dz = player->z - mob_.getZ();
    if (dx * dx + dy * dy + dz * dz > MAX_DISTANCE_SQ) return false;
    if (!context_->playerHeldItems) return false;
    const auto items = context_->playerHeldItems();
    if (!items) return false;
    for (const auto& item : *items) {
        if (!item.empty() && food_.count(item) != 0) return true;
    }
    return false;
}

bool TemptGoal::shouldContinue() {
    if (canBeScared_ && context_ && context_->nearestPlayer &&
        context_->playerLookAngles) {
        const auto player = context_->nearestPlayer();
        const auto angles = context_->playerLookAngles();
        if (player && angles) {
            const double dx = player->x - mob_.getX();
            const double dy = player->y - mob_.getY();
            const double dz = player->z - mob_.getZ();
            if (dx * dx + dy * dy + dz * dz < SCARE_DISTANCE_SQ) {
                // Java: player moved >0.1 or turned >5 deg while close
                // -> the mob bolts (canBeScared animals like cows).
                const double mx = player->x - lastPlayerX_;
                const double my = player->y - lastPlayerY_;
                const double mz = player->z - lastPlayerZ_;
                if (mx * mx + my * my + mz * mz > 0.010000000000000002 ||
                    std::abs(angles->at(0) - lastPlayerYaw_) > 5.0 ||
                    std::abs(angles->at(1) - lastPlayerPitch_) > 5.0) {
                    return false;
                }
            } else {
                lastPlayerX_ = player->x;
                lastPlayerY_ = player->y;
                lastPlayerZ_ = player->z;
            }
            lastPlayerYaw_ = angles->at(0);
            lastPlayerPitch_ = angles->at(1);
        }
    }
    return canStart();
}

void TemptGoal::start() {
    if (context_ && context_->nearestPlayer) {
        if (const auto player = context_->nearestPlayer()) {
            lastPlayerX_ = player->x;
            lastPlayerY_ = player->y;
            lastPlayerZ_ = player->z;
            hasPlayer_ = true;
        }
    }
    if (context_ && context_->playerLookAngles) {
        if (const auto angles = context_->playerLookAngles()) {
            lastPlayerYaw_ = angles->at(0);
            lastPlayerPitch_ = angles->at(1);
        }
    }
    active_ = true;
}

void TemptGoal::stop() {
    mob_.setSteerVelocity(0.0, 0.0);
    cooldown_ = 100;
    active_ = false;
    hasPlayer_ = false;
}

void TemptGoal::tick() {
    if (!context_ || !context_->nearestPlayer || !hasPlayer_) return;
    const auto player = context_->nearestPlayer();
    if (!player) return;
    // Java: look at the player, stop within 2.5 blocks, else approach.
    const double dx = player->x - mob_.getX();
    const double dz = player->z - mob_.getZ();
    if (dx * dx + dz * dz > 1.0e-4) {
        const float desired =
            static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(turnTowards(mob_.getYaw(), desired, 30.0f),
                         mob_.getPitch());
    }
    const double pdx = player->x - mob_.getX();
    const double pdy = player->y - mob_.getY();
    const double pdz = player->z - mob_.getZ();
    if (pdx * pdx + pdy * pdy + pdz * pdz < 6.25) {
        mob_.setSteerVelocity(0.0, 0.0);
    } else {
        const double dist = std::hypot(pdx, pdz);
        if (dist > 0.3) {
            mob_.setSteerVelocity(pdx / dist * speed_ * SPEED_SCALE,
                                  pdz / dist * speed_ * SPEED_SCALE);
        }
    }
}

} // namespace entity::ai
