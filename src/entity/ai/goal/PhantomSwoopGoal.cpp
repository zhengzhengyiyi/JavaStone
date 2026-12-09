#include "entity/ai/goal/PhantomSwoopGoal.h"

#include "entity/EntityType.h"
#include "entity/PassiveAnimalEntity.h"
#include "effect/StatusEffect.h"

#include <cmath>

namespace entity::ai {
namespace {

bool playerAttackable(const AiContext* context) {
    return !context || !context->playerAttackable ||
           context->playerAttackable();
}

} // namespace

PhantomSwoopGoal::PhantomSwoopGoal(PassiveAnimalEntity& mob) : mob_(mob) {
    setControls({GoalControl::MOVE, GoalControl::LOOK});
}

bool PhantomSwoopGoal::canStart() {
    if (!context_ || !context_->nearestPlayer) return false;
    const auto player = context_->nearestPlayer();
    if (!player || !playerAttackable(context_)) return false;
    const double dx = player->x - mob_.getX();
    const double dy = player->y - mob_.getY();
    const double dz = player->z - mob_.getZ();
    return dx * dx + dy * dy + dz * dz <= 24.0 * 24.0;
}

bool PhantomSwoopGoal::shouldContinue() {
    return canStart();
}

void PhantomSwoopGoal::start() {
    phaseTimer_ = 100;
    diving_ = false;
    orbitAngle_ = 0.0;
}

void PhantomSwoopGoal::stop() {
    mob_.setSteerVelocity(0.0, 0.0, 0.0);
}

void PhantomSwoopGoal::tick() {
    if (!context_ || !context_->nearestPlayer) return;
    const auto player = context_->nearestPlayer();
    if (!player) return;

    const double px = player->x, py = player->y, pz = player->z;
    const double dx = px - mob_.getX();
    const double dy = py - mob_.getY();
    const double dz = pz - mob_.getZ();
    const double distXZ = std::sqrt(dx * dx + dz * dz);

    // Face the player while circling/diving.
    if (distXZ > 1.0e-3) {
        const float desiredYaw =
            static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(entity::ai::turnTowards(mob_.getYaw(), desiredYaw,
                                                 30.0f),
                         mob_.getPitch());
    }

    // Contact damage: phantom hits for 3 + hunger, vex for 4 (Java
    // VexEntity attackDamage 4 / PhantomEntity 3 + hunger effect).
    const bool isVex = mob_.getType() &&
        mob_.getType()->identifier == "minecraft:vex";
    if (context_->hurtPlayer && distXZ < 1.6 && std::abs(dy) < 2.0 &&
        phaseTimer_ % 20 == 0) {
        context_->hurtPlayer(isVex ? 4.0f : 3.0f, mob_.getId(),
                             mob_.getX(), mob_.getZ());
        if (!isVex && context_->applyPlayerEffect) {
            // Java PhantomEntity: Hunger II for 6 seconds (120 ticks).
            context_->applyPlayerEffect(
                static_cast<int>(::effect::Id::HUNGER), 1, 120);
        }
    }

    if (--phaseTimer_ <= 0) {
        // Alternate ~5s of circling with a ~2s dive.
        diving_ = !diving_;
        phaseTimer_ = diving_ ? 40 : 100;
    }

    if (diving_) {
        // Java phantom dive: straight at the player's chest, fast.
        const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (dist > 1.0e-4) {
            const double speed = 0.9;
            mob_.setSteerVelocity(dx / dist * speed,
                                  (dy + 0.8) / dist * speed,
                                  dz / dist * speed);
        }
        return;
    }

    // Circle: orbit a point ~12 blocks above the player. steerY is
    // live for flying types so altitude is controllable.
    orbitAngle_ += 0.08;
    const double orbitRadius = 6.0;
    const double ox = px + std::cos(orbitAngle_) * orbitRadius;
    const double oz = pz + std::sin(orbitAngle_) * orbitRadius;
    const double oy = py + 12.0;
    const double tx = ox - mob_.getX();
    const double ty = oy - mob_.getY();
    const double tz = oz - mob_.getZ();
    const double td = std::sqrt(tx * tx + ty * ty + tz * tz);
    if (td > 1.0e-4) {
        const double speed = 0.35;
        mob_.setSteerVelocity(tx / td * speed, ty / td * speed,
                              tz / td * speed);
    }
}

} // namespace entity::ai
