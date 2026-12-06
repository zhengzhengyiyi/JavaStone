#include "entity/ai/goal/BlazeGoal.h"

#include "entity/PassiveAnimalEntity.h"

#include <algorithm>
#include <cmath>

namespace entity::ai {
namespace {

// Steer velocities that read as a slow blaze drift (~4 blocks/sec).
constexpr double SPEED = 0.07;
constexpr double VERTICAL_SPEED = 0.05;
constexpr double PLAYER_RANGE = 18.0;
constexpr int RETARGET_TICKS = 40;

} // namespace

BlazeGoal::BlazeGoal(PassiveAnimalEntity& mob) : mob_(mob) {
    setControls({GoalControl::MOVE});
}

void BlazeGoal::faceToward(double x, double z) {
    const double dx = x - mob_.getX();
    const double dz = z - mob_.getZ();
    if (dx * dx + dz * dz < 1.0e-4) return;
    const float desired = static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
    mob_.setRotation(turnTowards(mob_.getYaw(), desired, 20.0f), mob_.getPitch());
}

namespace {

// Creative/spectator players provoke nothing and aren't attack targets.
bool playerAttackable(const AiContext* context) {
    return !context || !context->playerAttackable ||
           context->playerAttackable();
}

} // namespace

void BlazeGoal::pickTarget(bool nearPlayer) {
    auto& rng = mob_.getRandom();
    std::uniform_real_distribution<double> offset(-1.0, 1.0);
    if (nearPlayer && playerAttackable(context_) &&
        context_ && context_->nearestPlayer) {
        const auto player = context_->nearestPlayer();
        if (player) {
            // Hover at blaze-fight range around the player.
            const double angle = mob_.nextFloat() * 6.2831853;
            const double radius = 5.0 + mob_.nextFloat() * 4.0;
            targetX_ = player->x + std::cos(angle) * radius;
            targetZ_ = player->z + std::sin(angle) * radius;
            targetY_ = player->y + 1.0 + mob_.nextFloat() * 2.5;
            retargetTicks_ = RETARGET_TICKS;
            return;
        }
    }
    targetX_ = mob_.getX() + offset(rng) * 5.0;
    targetZ_ = mob_.getZ() + offset(rng) * 5.0;
    targetY_ = std::clamp(mob_.getY() + offset(rng) * 3.0, 1.0, 120.0);
    retargetTicks_ = RETARGET_TICKS;
}

void BlazeGoal::start() {
    retargetTicks_ = 0;
    stuckTicks_ = 0;
    lastX_ = mob_.getX();
    lastZ_ = mob_.getZ();
    pickTarget(false);
}

void BlazeGoal::stop() {
    mob_.setSteerVelocity(0.0, 0.0, 0.0);
}

void BlazeGoal::tick() {
    bool nearPlayer = false;
    if (playerAttackable(context_) && context_ && context_->nearestPlayer) {
        if (const auto player = context_->nearestPlayer()) {
            const double dx = player->x - mob_.getX();
            const double dy = player->y - mob_.getY();
            const double dz = player->z - mob_.getZ();
            nearPlayer = dx * dx + dy * dy + dz * dz < PLAYER_RANGE * PLAYER_RANGE;
        }
    }

    const double dx = targetX_ - mob_.getX();
    const double dy = targetY_ - mob_.getY();
    const double dz = targetZ_ - mob_.getZ();
    const double distance = std::sqrt(dx * dx + dz * dz);
    if (--retargetTicks_ <= 0 || (distance < 1.0 && std::abs(dy) < 1.0)) {
        pickTarget(nearPlayer);
    }

    const double sx = distance > 0.2 ? dx / distance * SPEED : 0.0;
    const double sz = distance > 0.2 ? dz / distance * SPEED : 0.0;
    const double sy = std::clamp(dy * 0.08, -VERTICAL_SPEED, VERTICAL_SPEED);
    mob_.setSteerVelocity(sx, sy, sz);
    if (nearPlayer) faceToward(mob_.getX() + sx, mob_.getZ() + sz);

    // Stuck detection: hover targets inside solid geometry would pin the
    // blaze forever — retarget early like WanderAroundGoal does.
    if (++stuckTicks_ % 20 == 0) {
        const double moved = std::hypot(mob_.getX() - lastX_, mob_.getZ() - lastZ_);
        lastX_ = mob_.getX();
        lastZ_ = mob_.getZ();
        if (moved < 0.05) pickTarget(nearPlayer);
    }
}

} // namespace entity::ai
