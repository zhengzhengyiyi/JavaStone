#include "entity/ai/goal/SlimeHopGoal.h"

#include "entity/PassiveAnimalEntity.h"

#include <cmath>

namespace entity::ai {

SlimeHopGoal::SlimeHopGoal(PassiveAnimalEntity& mob)
    : mob_(mob),
      rng_(static_cast<std::uint32_t>(mob.getId()) * 2654435761u +
           0x9e3779b9u) {
    setControls({GoalControl::MOVE});
}

void SlimeHopGoal::start() {
    hopCooldown_ = 10;
    dirX_ = dirZ_ = 0.0;
}

void SlimeHopGoal::stop() {
    mob_.setSteerVelocity(0.0, 0.0);
}

void SlimeHopGoal::tick() {
    // Java slime contact damage: overlapping the player hurts for
    // roughly the slime's size.
    if (context_ && context_->nearestPlayer && context_->hurtPlayer &&
        context_->playerAttackable && context_->playerAttackable()) {
        if (const auto player = context_->nearestPlayer()) {
            const double dx = player->x - mob_.getX();
            const double dz = player->z - mob_.getZ();
            const double reach = mob_.getMobSize() * 0.6 + 0.6;
            if (dx * dx + dz * dz < reach * reach &&
                std::abs(player->y - mob_.getY()) < 1.5) {
                context_->hurtPlayer(
                    static_cast<float>(std::max(1, mob_.getMobSize())),
                    mob_.getId(), mob_.getX(), mob_.getZ());
            }
        }
    }

    if (hopCooldown_ > 0) --hopCooldown_;
    if (!mob_.isOnGround()) {
        // Airborne: keep a little forward drift from the last hop.
        mob_.setSteerVelocity(dirX_ * 0.4, dirZ_ * 0.4);
        return;
    }
    if (hopCooldown_ > 0) {
        mob_.setSteerVelocity(0.0, 0.0);
        return;
    }

    // Pick a hop direction: toward the player when one is in ~16
    // blocks (Java slime moveControl targets the attack target),
    // else a random wander heading.
    bool towardPlayer = false;
    if (context_ && context_->nearestPlayer) {
        if (const auto player = context_->nearestPlayer()) {
            const double dx = player->x - mob_.getX();
            const double dz = player->z - mob_.getZ();
            const double d2 = dx * dx + dz * dz;
            if (d2 < 16.0 * 16.0 && d2 > 1.0e-4) {
                const double inv = 1.0 / std::sqrt(d2);
                dirX_ = dx * inv;
                dirZ_ = dz * inv;
                towardPlayer = true;
            }
        }
    }
    if (!towardPlayer) {
        const double angle =
            std::uniform_real_distribution<double>(0.0, 6.2831853)(rng_);
        dirX_ = std::cos(angle);
        dirZ_ = std::sin(angle);
    }
    // Bigger slimes hop slower but harder (Java hop timing scales down
    // with size); jump power ~0.5 clears a block for size 1.
    hopCooldown_ = std::max(4, 14 - mob_.getMobSize() * 2);
    const double speed = towardPlayer ? 0.32 : 0.22;
    mob_.setSteerVelocity(dirX_ * speed, dirZ_ * speed);
    mob_.requestJumpPower(0.42 + mob_.getMobSize() * 0.06);
}

} // namespace entity::ai
