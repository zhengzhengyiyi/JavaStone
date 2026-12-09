#include "entity/ai/goal/EndermanGoal.h"

#include "block/Blocks.h"
#include "entity/PassiveAnimalEntity.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace entity::ai {
namespace {

// Java enderman: melee attack ~7 damage, stare aggro within 64 blocks.
constexpr double SPEED = 0.12;
constexpr double STARE_RANGE = 64.0;
// Java TeleportTowardsPlayerGoal.lookAtPlayerWarmup.
constexpr int STARE_WARMUP_TICKS = 5;
constexpr int AGGRO_TICKS = 400;     // ~20s of anger after losing sight
constexpr int ATTACK_COOLDOWN = 20;
constexpr float ATTACK_DAMAGE = 7.0f;
// Java EndermanEntity.getActiveEyeHeight.
constexpr double MOB_EYE_HEIGHT = 2.55;

// Player look convention (same as LookAtEntityGoal): yaw 0 faces +Z,
// positive pitch looks down.
Math::Vec3d playerLookVector(float yawDeg, float pitchDeg) {
    const double yaw = yawDeg * M_PI / 180.0;
    const double pitch = pitchDeg * M_PI / 180.0;
    const double cp = std::cos(pitch);
    return {-std::sin(yaw) * cp, -std::sin(pitch), std::cos(yaw) * cp};
}

} // namespace

EndermanGoal::EndermanGoal(PassiveAnimalEntity& mob) : mob_(mob) {
    setControls({GoalControl::MOVE});
}

bool EndermanGoal::playerStaresAtMe() const {
    if (!context_ || !context_->nearestPlayer || !context_->playerLookAngles)
        return false;
    // Java isPlayerStaring: a carved pumpkin on the head blocks the stare.
    if (context_->playerWearingPumpkin && context_->playerWearingPumpkin())
        return false;
    const auto player = context_->nearestPlayer();
    const auto angles = context_->playerLookAngles();
    if (!player || !angles) return false;

    // Java: vector from the player's eye to the enderman's eye
    // (bbox.y1 + standingEyeHeight 2.55).
    const double px = player->x, py = player->y + 1.62, pz = player->z;
    const double ex = mob_.getX();
    const double ey = mob_.getY() + MOB_EYE_HEIGHT;
    const double ez = mob_.getZ();
    const double dx = ex - px;
    const double dy = ey - py;
    const double dz = ez - pz;
    const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (dist > STARE_RANGE || dist < 1.0e-3) return false;

    const Math::Vec3d look = playerLookVector((*angles)[0], (*angles)[1]);
    // Java: e > 1.0 - 0.025/d — the allowed angular miss shrinks with
    // distance (a fixed ~linear offset tolerance, not a fixed cone).
    const double dot = (look.x * dx + look.y * dy + look.z * dz) / dist;
    if (dot <= 1.0 - 0.025 / dist) return false;
    // Java player.canSee(this): opaque blocks between the eyes break the
    // stare. The hook is optional; empty means "always visible".
    if (context_->hasLineOfSight &&
        !context_->hasLineOfSight(Math::Vec3d(px, py, pz),
                                  Math::Vec3d(ex, ey, ez)))
        return false;
    return true;
}

bool EndermanGoal::canStart() {
    if (aggroTicks_ > 0) return true;
    // Java: taking damage aggros immediately; staring must be held for
    // lookAtPlayerWarmup (5) consecutive ticks first.
    if (mob_.getFleeTime() > 0) {
        aggroTicks_ = AGGRO_TICKS;
        return true;
    }
    if (playerStaresAtMe()) {
        if (++stareTicks_ >= STARE_WARMUP_TICKS) {
            stareTicks_ = 0;
            aggroTicks_ = AGGRO_TICKS;
            return true;
        }
    } else {
        stareTicks_ = 0;
    }
    return false;
}

bool EndermanGoal::shouldContinue() {
    if (aggroTicks_ <= 0) return false;
    // De-aggro when the player leaves the area entirely.
    if (context_ && context_->nearestPlayer) {
        if (const auto player = context_->nearestPlayer()) {
            const double dx = player->x - mob_.getX();
            const double dy = player->y - mob_.getY();
            const double dz = player->z - mob_.getZ();
            if (dx * dx + dy * dy + dz * dz > 48.0 * 48.0) return false;
        }
    }
    return true;
}

void EndermanGoal::start() {
    attackCooldown_ = 0;
    teleportCooldown_ = 0;
    stuckTicks_ = 0;
    lastX_ = mob_.getX();
    lastZ_ = mob_.getZ();
}

void EndermanGoal::stop() {
    mob_.setSteerVelocity(0.0, 0.0);
}

bool EndermanGoal::tryTeleport() {
    if (!context_ || !context_->collides || !context_->getBlockId) return false;
    auto& rng = mob_.getRandom();
    std::uniform_real_distribution<double> offset(-8.0, 8.0);
    std::uniform_real_distribution<double> lift(-2.0, 4.0);
    const Math::Box bounds = mob_.getBoundingBox();
    const double halfWidth = (bounds.x2 - bounds.x1) * 0.5;
    const double height = bounds.y2 - bounds.y1;
    for (int attempt = 0; attempt < 8; ++attempt) {
        const double nx = mob_.getX() + offset(rng);
        const double ny = mob_.getY() + lift(rng);
        const double nz = mob_.getZ() + offset(rng);
        const Math::Box feet(nx - halfWidth, ny, nz - halfWidth,
                             nx + halfWidth, ny + height, nz + halfWidth);
        if (context_->collides(feet)) continue;
        // Require solid-ish ground one block below the feet.
        const std::uint16_t below = context_->getBlockId(
            static_cast<int>(std::floor(nx)),
            static_cast<int>(std::floor(ny)) - 1,
            static_cast<int>(std::floor(nz)));
        if (below == 0) continue;   // AIR
        const std::string& belowName = block::Blocks::fromRawId(below).name;
        if (belowName == "minecraft:lava" || belowName == "minecraft:cactus")
            continue;
        mob_.setPosition(nx, ny, nz, mob_.getYaw(), mob_.getPitch());
        mob_.resetMotion();
        return true;
    }
    return false;
}

void EndermanGoal::tick() {
    --aggroTicks_;
    if (playerStaresAtMe() || mob_.getFleeTime() > 0) {
        aggroTicks_ = AGGRO_TICKS;   // keep anger while provoked
    }
    if (!context_ || !context_->nearestPlayer) return;
    const auto player = context_->nearestPlayer();
    if (!player) return;

    const double dx = player->x - mob_.getX();
    const double dy = (player->y + 1.0) - mob_.getY();
    const double dz = player->z - mob_.getZ();
    const double distance = std::sqrt(dx * dx + dz * dz);

    // Face the player (Java EndermanEntity looks at its target).
    if (distance > 1.0e-3) {
        const float desiredYaw =
            static_cast<float>(std::atan2(-dx, dz) * 180.0 / M_PI);
        mob_.setRotation(turnTowards(mob_.getYaw(), desiredYaw, 25.0f),
                         mob_.getPitch());
    }

    // Creative/spectator players provoke aggro (stare/hit) but aren't
    // attack targets — no chase, no melee (Java abilities check).
    const bool attackable =
        !context_->playerAttackable || context_->playerAttackable();
    if (!attackable) {
        mob_.setSteerVelocity(0.0, 0.0);
        if (attackCooldown_ > 0) --attackCooldown_;
    } else if (distance < 2.2 && std::abs(dy) < 2.5) {
        mob_.setSteerVelocity(0.0, 0.0);
        if (attackCooldown_ <= 0 && context_->hurtPlayer) {
            attackCooldown_ = ATTACK_COOLDOWN;
            context_->hurtPlayer(ATTACK_DAMAGE, mob_.getId(),
                                 mob_.getX(), mob_.getZ());
        }
    } else {
        mob_.setSteerVelocity(dx / std::max(distance, 1.0e-3) * SPEED,
                              dz / std::max(distance, 1.0e-3) * SPEED);
        if (dy > 1.2 && mob_.isOnGround()) mob_.requestJump();
    }
    if (attackCooldown_ > 0) --attackCooldown_;

    // Java endermen teleport when stuck and occasionally while fighting.
    if (++stuckTicks_ % 20 == 0) {
        const double moved = std::hypot(mob_.getX() - lastX_, mob_.getZ() - lastZ_);
        lastX_ = mob_.getX();
        lastZ_ = mob_.getZ();
        if (moved < 0.05) tryTeleport();
    }
    if (--teleportCooldown_ <= 0) {
        teleportCooldown_ = 60 + mob_.nextInt(80);
        if (mob_.nextInt(4) == 0) tryTeleport();
    }
}

} // namespace entity::ai
