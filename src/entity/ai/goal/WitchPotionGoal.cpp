#include "entity/ai/goal/WitchPotionGoal.h"

#include "entity/EntityType.h"
#include "entity/PassiveAnimalEntity.h"

#include <cmath>

namespace entity::ai {
namespace {

bool playerAttackable(const AiContext* context) {
    return !context || !context->playerAttackable ||
           context->playerAttackable();
}

} // namespace

WitchPotionGoal::WitchPotionGoal(PassiveAnimalEntity& mob)
    : mob_(mob),
      rng_(static_cast<std::uint32_t>(mob.getId()) * 2654435761u +
           0x9e3779b9u) {
    setControls({GoalControl::MOVE, GoalControl::LOOK});
}

bool WitchPotionGoal::canStart() {
    if (!context_ || !context_->nearestPlayer || !context_->splashPotion)
        return false;
    const auto player = context_->nearestPlayer();
    if (!player || !playerAttackable(context_)) return false;
    const double dx = player->x - mob_.getX();
    const double dy = player->y - mob_.getY();
    const double dz = player->z - mob_.getZ();
    return dx * dx + dy * dy + dz * dz <= 16.0 * 16.0;
}

bool WitchPotionGoal::shouldContinue() {
    return canStart();
}

void WitchPotionGoal::start() {
    throwTimer_ = 40 + static_cast<int>(rng_() % 60);  // Java ~2-5s cadence
}

void WitchPotionGoal::stop() {
    mob_.setSteerVelocity(0.0, 0.0);
}

void WitchPotionGoal::tick() {
    if (!context_ || !context_->nearestPlayer || !context_->splashPotion)
        return;
    const auto player = context_->nearestPlayer();
    if (!player) return;

    const double dx = player->x - mob_.getX();
    const double dy = player->y - mob_.getY();
    const double dz = player->z - mob_.getZ();
    const double distXZ = std::sqrt(dx * dx + dz * dz);
    const double dist = std::sqrt(distXZ * distXZ + dy * dy);

    // Face the player.
    if (distXZ > 1.0e-3) {
        const float desiredYaw =
            static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(entity::ai::turnTowards(mob_.getYaw(), desiredYaw,
                                                 20.0f),
                         mob_.getPitch());
    }

    // Keep ~10 blocks: approach beyond 14, retreat inside 6.
    double mx = 0.0, mz = 0.0;
    if (distXZ > 14.0) {
        mx = dx / distXZ * 0.22;
        mz = dz / distXZ * 0.22;
    } else if (distXZ < 6.0) {
        mx = -dx / distXZ * 0.18;
        mz = -dz / distXZ * 0.18;
    } else {
        // Slow strafe while potion is on cooldown.
        mx = (-dz / distXZ) * 0.12;
        mz = (dx / distXZ) * 0.12;
    }
    mob_.setSteerVelocity(mx, mz);
    if (mob_.isOnGround() && dy > 1.0) mob_.requestJump();

    if (throwTimer_ > 0) --throwTimer_;
    if (throwTimer_ <= 0 && dist < 16.0) {
        throwTimer_ = 60 + static_cast<int>(rng_() % 80);  // ~3-7s
        // Java WitchEntity potion selection: harming when close,
        // otherwise slowness/poison/weakness weighted by distance.
        std::string type;
        const int roll = static_cast<int>(rng_() % 100);
        if (distXZ < 8.0 || roll < 35) {
            type = "minecraft:harming";
        } else if (roll < 60) {
            type = "minecraft:slowness";
        } else if (roll < 80) {
            type = "minecraft:poison";
        } else {
            type = "minecraft:weakness";
        }
        // Lob toward the player's chest with an upward arc —
        // ThrowablePotionEntity-style ballistic, ~1.2 blocks/tick.
        const double flight = std::max(8.0, distXZ * 0.55);
        const double vx = (player->x - mob_.getX()) / flight;
        const double vz = (player->z - mob_.getZ()) / flight;
        // vy solves y(t)=y0+vy*t-0.04*t^2 for target height.
        const double y0 = mob_.getY() + 1.5;
        const double vy = (player->y + 1.0 - y0 + 0.04 * flight * flight) /
                          flight;
        context_->splashPotion(mob_.getX(), mob_.getY() + 1.5, mob_.getZ(),
                               vx, vy, vz, type, mob_.getDimension());
    }
}

} // namespace entity::ai
