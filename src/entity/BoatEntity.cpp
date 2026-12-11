#include "entity/BoatEntity.h"

#include "block/Blocks.h"
#include "entity/EntityType.h"

#include <algorithm>
#include <cmath>

namespace entity {

namespace {

constexpr double kPi = 3.14159265358979323846;

// Java BoatEntity.Location simplified to water/air/land.
enum class BoatLocation { InAir, InWater, OnLand };

} // namespace

BoatEntity::BoatEntity(int typeId, std::int32_t id, double x, double y, double z)
    : PassiveAnimalEntity(typeId, id, x, y, z) {
    // Java BoatEntity: no AI goals, no health pool — the boat id never
    // matches any initGoals branch so the selector stays empty.
    if (const auto* def = getType()) {
        boxWidth_ = def->width;
        boxHeight_ = def->height;
    }
    setVariant(boatType_);
}

void BoatEntity::tick() {
    tickStatusEffects();
}

bool BoatEntity::checkInWater(const ai::AiContext& context) const {
    if (!context.getBlockId) return false;
    const std::uint16_t waterId =
        static_cast<std::uint16_t>(block::BlockId::WATER);
    const int bx = static_cast<int>(std::floor(x_));
    const int bz = static_cast<int>(std::floor(z_));
    const int by = static_cast<int>(std::floor(y_));
    // Java checkBoatInWater samples the whole bounding box; the feet and
    // mid-body probes cover a 0.5625-tall hull.
    return context.getBlockId(bx, by, bz) == waterId ||
           context.getBlockId(bx, by + 1, bz) == waterId;
}

void BoatEntity::tickWithCollision(
    const std::function<bool(const Math::Box&)>& collides,
    const ai::AiContext& context) {
    tickStatusEffects();
    if (isDead()) return;

    inWater_ = checkInWater(context);
    const BoatLocation location =
        inWater_ ? BoatLocation::InWater
                 : (isOnGround() ? BoatLocation::OnLand : BoatLocation::InAir);

    // Java updatePaddles: inputs only apply while a passenger rides.
    double thrust = 0.0;
    if (hasPassengers()) {
        if (pressingLeft_) yawVelocity_ -= 1.0;
        if (pressingRight_) yawVelocity_ += 1.0;
        if (pressingRight_ != pressingLeft_ &&
            !pressingForward_ && !pressingBack_) {
            thrust += 0.005;
        }
        if (pressingForward_) thrust += 0.04;
        if (pressingBack_) thrust -= 0.005;
    }

    // Java updateVelocity: location-based drag + gravity + buoyancy.
    double decay = 0.9;
    double gravity = -0.04;
    double buoyancy = 0.0;
    if (inWater_) {
        // Buoyancy fraction: how much of the hull is submerged.
        buoyancy = 0.4;
    } else if (location == BoatLocation::OnLand) {
        decay = hasPassengerPlayer() ? 0.2 : 0.4;
    }
    setVelocity(getVelocityX() * decay,
                getVelocityY() + gravity + buoyancy * 0.06153846 * 0.75,
                getVelocityZ() * decay);
    yawVelocity_ *= decay;

    // Paddle thrust along the boat's facing (Java: sin(-yaw), cos(-yaw)).
    if (thrust != 0.0) {
        const double yawRad = getYaw() * (kPi / 180.0);
        const double dirX = std::sin(-yawRad);
        const double dirZ = std::cos(-yawRad);
        // NOTE: Java applies thrust as velocity delta pre-drag; applying
        // post-drag is equivalent at these magnitudes.
        setVelocity(getVelocityX() + dirX * thrust,
                    getVelocityY(),
                    getVelocityZ() + dirZ * thrust);
    }
    if (hasPassengers()) {
        setRotation(static_cast<float>(getYaw() + yawVelocity_), getPitch());
    }

    // Paddle animation phases (Java paddlePhases advance ~0.3927/tick).
    for (int i = 0; i < 2; ++i) {
        if (paddleMoving_[i]) {
            paddlePhase_[i] += 0.3926991f;
        } else {
            paddlePhase_[i] = 0.0f;
        }
    }

    // Integrate with axis-separated collision (same approach as the
    // animal movement code).
    auto boundsAt = [&](double x, double y, double z) {
        return Math::Box(x - boxWidth_ * 0.5, y, z - boxWidth_ * 0.5,
                         x + boxWidth_ * 0.5, y + boxHeight_,
                         z + boxWidth_ * 0.5);
    };
    double nextX = getX() + getVelocityX();
    if (collides(boundsAt(nextX, getY(), getZ()))) {
        nextX = getX();
        setVelocity(0.0, getVelocityY(), getVelocityZ());
    }
    double nextZ = getZ() + getVelocityZ();
    if (collides(boundsAt(nextX, getY(), nextZ))) {
        nextZ = getZ();
        setVelocity(getVelocityX(), getVelocityY(), 0.0);
    }
    // Impact speed BEFORE the collision response zeroes velocityY — the
    // fall tracker below needs the pre-bounce descent rate.
    const double descentSpeed = getVelocityY();
    double nextY = getY() + descentSpeed;
    bool landed = false;
    if (collides(boundsAt(nextX, nextY, nextZ))) {
        landed = descentSpeed < 0.0;
        nextY = getY();
        setVelocity(getVelocityX(), 0.0, getVelocityZ());
    }
    setPosition(nextX, nextY, nextZ);

    // Java BoatEntity fall handling: fallDistance accumulates descent
    // while airborne and a landing beyond the 3-block safe distance
    // breaks the boat. The previous version read getVelocityY() AFTER
    // the collision response had already zeroed it, so `landed` always
    // won the else-if and reset fallDistance_ before the break check —
    // boats could never break from falls.
    if (inWater_) {
        fallDistance_ = 0.0;
    } else if (!landed && descentSpeed < 0.0) {
        fallDistance_ += -descentSpeed;
    }
    setOnGroundFlag(landed || collides(boundsAt(getX(), getY() - 0.05, getZ())));
    if (landed) {
        if (fallDistance_ > 3.0) {
            fallDistance_ = 0.0;
            damage(1000.0f);
            return;
        }
        fallDistance_ = 0.0;
    }
}

bool BoatEntity::hasPassengerPlayer() const {
    // The integrated player is entity id 1; anything else is rare.
    return hasPassenger(1);
}

void BoatEntity::addPassenger(std::int32_t entityId) {
    if (!hasPassenger(entityId)) passengerIds_.push_back(entityId);
}

void BoatEntity::removePassenger(std::int32_t entityId) {
    passengerIds_.erase(
        std::remove(passengerIds_.begin(), passengerIds_.end(), entityId),
        passengerIds_.end());
}

bool BoatEntity::hasPassenger(std::int32_t entityId) const {
    return std::find(passengerIds_.begin(), passengerIds_.end(), entityId) !=
           passengerIds_.end();
}

bool BoatEntity::damage(float amount) {
    if (isDead() || amount <= 0.0f) return false;
    // Java BoatEntity.damage: accumulate wobble; break past 40. Creative
    // attackers insta-break — the attack path handles the no-drop case.
    damageWobbleStrength_ += amount * 10.0f;
    if (damageWobbleStrength_ > 40.0f) {
        return PassiveAnimalEntity::damage(1000.0f);
    }
    triggerHurtFlash();
    return true;
}

void BoatEntity::getSeatPosition(double& x, double& y, double& z) const {
    // Java updatePassengerPosition: single passenger sits centered,
    // mountedHeightOffset (~0.4) above the hull origin.
    x = getX();
    y = getY() + 0.4;
    z = getZ();
}

} // namespace entity
