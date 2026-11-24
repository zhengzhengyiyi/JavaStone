#include "client/ClientPlayerEntity.h"
#include "client/IntegratedClient.h"

#include <cmath>
#include <utility>

namespace client {

ClientPlayerEntity::ClientPlayerEntity(std::string name, std::int32_t id)
    : ::PlayerEntity(std::move(name), id) {}

void ClientPlayerEntity::setInput(bool forward, bool backward, bool left, bool right, bool jump,
                                  bool sneaking, bool sprint) {
    inputForward_ = forward;
    inputBackward_ = backward;
    inputLeft_ = left;
    inputRight_ = right;
    jumpDown_ = jump;
    sneakDown_ = sneaking;
    sprintDown_ = sprint;
}

Math::Box ClientPlayerEntity::getBoundingBox() const {
    const double height = sneakDown_ ? kSneakingHeight : kHeight;
    return Math::Box(x_ - kWidth * 0.5, y_, z_ - kWidth * 0.5,
                     x_ + kWidth * 0.5, y_ + height, z_ + kWidth * 0.5);
}

double ClientPlayerEntity::getStandingEyeHeight() const {
    return sneakDown_ ? kSneakingEyeHeight : kStandingEyeHeight;
}
bool ClientPlayerEntity::isOnGround() const { return onGround_; }
float ClientPlayerEntity::getLimbAngle() const { return limbAngle_; }
float ClientPlayerEntity::getLimbDistance() const { return limbDistance_; }

void ClientPlayerEntity::tickMovement(const ClientWorld& world) {
    // Toggle sprint on Control press (edge detection)
    if (sprintDown_ && !sprintWasDown_) {
        sprintToggled_ = !sprintToggled_;
    }
    sprintWasDown_ = sprintDown_;
    if (creative_) {
        if (jumpDown_ && !jumpWasDown_) {
            if (ticksSinceJumpPress_ <= 7) {
                creativeFlying_ = !creativeFlying_;
                velocity_ = Math::Vec3d();
            }
            ticksSinceJumpPress_ = 0;
        } else if (ticksSinceJumpPress_ < 100) {
            ++ticksSinceJumpPress_;
        }
    }
    jumpWasDown_ = jumpDown_;

    // Jump whenever the key is held and we're on the ground — like Java,
    // which re-jumps on every landing so holding space auto-hops. The old
    // !wasOnGround_ edge meant space did nothing while standing still.
    if (jumpDown_ && onGround_) {
        velocity_.y = kJumpVelocity;
        // Add sprint momentum when jumping (matching Java lines 1544-1547)
        if (sprintToggled_) {
            const double yawRadians = yaw_ * (M_PI / 180.0);
            velocity_.x += -std::sin(yawRadians) * 0.2;
            velocity_.z += std::cos(yawRadians) * 0.2;
        }
    }
    wasOnGround_ = onGround_;

    const double yawRadians = yaw_ * (M_PI / 180.0);
    const double forwardX = -std::sin(yawRadians);
    const double forwardZ = std::cos(yawRadians);
    const double rightX = -std::cos(yawRadians);
    const double rightZ = -std::sin(yawRadians);
    double inputX = (inputForward_ ? forwardX : 0.0) - (inputBackward_ ? forwardX : 0.0) +
                    (inputRight_ ? rightX : 0.0) - (inputLeft_ ? rightX : 0.0);
    double inputZ = (inputForward_ ? forwardZ : 0.0) - (inputBackward_ ? forwardZ : 0.0) +
                    (inputRight_ ? rightZ : 0.0) - (inputLeft_ ? rightZ : 0.0);
    const double inputLength = std::sqrt(inputX * inputX + inputZ * inputZ);
    if (inputLength > 1.0) {
        inputX /= inputLength;
        inputZ /= inputLength;
    }

    if (spectator_) {
        const double forwardInput = (inputForward_ ? 1.0 : 0.0) - (inputBackward_ ? 1.0 : 0.0);
        const double strafeInput = (inputRight_ ? 1.0 : 0.0) - (inputLeft_ ? 1.0 : 0.0);
        const double pitchRadians = pitch_ * (M_PI / 180.0);
        const double forwardPitchScale = std::cos(pitchRadians);
        double spectatorX = forwardInput * forwardX * forwardPitchScale + strafeInput * rightX;
        double spectatorY = -forwardInput * std::sin(pitchRadians) +
                            (jumpDown_ ? 1.0 : 0.0) - (sneakDown_ ? 1.0 : 0.0);
        double spectatorZ = forwardInput * forwardZ * forwardPitchScale + strafeInput * rightZ;
        const double input3DLength = std::sqrt(spectatorX * spectatorX + spectatorY * spectatorY +
                                               spectatorZ * spectatorZ);
        if (input3DLength > 1.0) {
            spectatorX /= input3DLength;
            spectatorY /= input3DLength;
            spectatorZ /= input3DLength;
        }
        constexpr double baseSpectatorSpeed = 0.15;
        const double spectatorSpeed = baseSpectatorSpeed * spectatorSpeedMultiplier_;
        const double previousX = x_;
        const double previousZ = z_;
        setPosition(x_ + spectatorX * spectatorSpeed, y_ + spectatorY * spectatorSpeed,
                    z_ + spectatorZ * spectatorSpeed);
        velocity_ = Math::Vec3d();
        onGround_ = false;
        wasOnGround_ = false;
        limbDistance_ += (static_cast<float>(std::min(1.0,
            std::sqrt((x_ - previousX) * (x_ - previousX) + (z_ - previousZ) * (z_ - previousZ)) * 4.0)) -
            limbDistance_) * 0.4f;
        limbAngle_ += limbDistance_;
        return;
    }

    if (sneakDown_) {
        inputX *= 0.3;
        inputZ *= 0.3;
    }

    // Clear sprint toggle when no movement
    const bool hasMovement = inputForward_ || inputBackward_ || inputLeft_ || inputRight_;
    if (!hasMovement) {
        sprintToggled_ = false;
    }

    // Sprint when toggled AND there's movement
    const bool isSprinting = sprintToggled_ && hasMovement && !sneakDown_;

    // Java LivingEntity.travel: water gets its own movement branch — much
    // weaker acceleration than land/air, and creative flight is exempt.
    const bool inWater = !(creative_ && creativeFlying_) &&
                         world.isTouchingWater(getBoundingBox());

    // Sprint increases movement speed by 30% (matching Java line 133)
    const double acceleration = inWater ? kWaterMoveAcceleration
        : (onGround_ ? kMoveAcceleration : kAirMoveAcceleration);
    const double sprintMultiplier = isSprinting ? 1.3 : 1.0;
    const bool wasOnGround = onGround_;
    const double surfaceSlipperiness = world.getGroundSlipperiness(getBoundingBox());
    velocity_.x += inputX * acceleration * sprintMultiplier;
    velocity_.z += inputZ * acceleration * sprintMultiplier;
    if (creative_ && creativeFlying_) {
        velocity_.y = ((jumpDown_ ? 1.0 : 0.0) - (sneakDown_ ? 1.0 : 0.0)) * 0.25;
    }
    Math::Vec3d movementVelocity = velocity_;
    if (sneakDown_ && (onGround_ || world.hasSupport(getBoundingBox()))) {
        movementVelocity = world.adjustMovementForSneaking(getBoundingBox(), movementVelocity);
        velocity_.x = movementVelocity.x;
        velocity_.z = movementVelocity.z;
    }
    const double previousX = x_;
    const double previousZ = z_;
    const ClientWorld::MoveResult movement = world.move(getBoundingBox(), movementVelocity);
    setPosition(x_ + movement.movement.x, y_ + movement.movement.y, z_ + movement.movement.z);
    onGround_ = movement.onGround;
    if (movement.horizontalCollision) {
        if (movement.movement.x != movementVelocity.x) velocity_.x = 0.0;
        if (movement.movement.z != movementVelocity.z) velocity_.z = 0.0;
    }
    if (movement.verticalCollision) {
        velocity_.y = 0.0;
    }
    if (inWater) {
        // Java updateSwimming/swimUpward: holding jump in water swims
        // upward when not on the ground or the water is deeper than ~0.4.
        const Math::Box bounds = getBoundingBox();
        if (jumpDown_ &&
            (!onGround_ || world.isWaterAt(
                (bounds.x1 + bounds.x2) * 0.5, bounds.y1 + 0.5,
                (bounds.z1 + bounds.z2) * 0.5))) {
            velocity_.y += kSwimUpVelocity;
        }
        // Java travel water branch: velocity *= (f, 0.8, f) where f is 0.9
        // while sprinting and 0.8 otherwise; non-sprinters sink slowly.
        // Java ClientPlayerEntity: sneaking while touching water calls
        // method_6093 — a steady -0.04/tick descent.
        if (sneakDown_) velocity_.y -= 0.04;
        const double waterDrag = isSprinting ? kWaterSprintDrag : kWaterDrag;
        velocity_.x *= waterDrag;
        velocity_.z *= waterDrag;
        velocity_.y *= kWaterVerticalDrag;
        if (!isSprinting) velocity_.y -= kWaterSinkSpeed;
    } else {
        const double friction = wasOnGround
            ? surfaceSlipperiness * kHorizontalAirDrag
            : kHorizontalAirDrag;
        velocity_.x *= friction;
        velocity_.z *= friction;
        // Only apply gravity if not on ground (matching Java's logic at line 1674-1676)
        if (creative_ && creativeFlying_) {
            if (movement.verticalCollision) velocity_.y = 0.0;
        } else if (!onGround_) {
            velocity_.y = (velocity_.y - kGravity) * kAirDrag;
            // Clamp velocity to prevent instant falling (terminal velocity)
            if (velocity_.y < -3.0) {
                velocity_.y = -3.0;
            }
        } else {
            velocity_.y = 0.0;
        }
    }

    const double deltaX = x_ - previousX;
    const double deltaZ = z_ - previousZ;
    limbDistance_ += (static_cast<float>(std::min(1.0, std::sqrt(deltaX * deltaX + deltaZ * deltaZ) * 4.0)) - limbDistance_) * 0.4f;
    limbAngle_ += limbDistance_;
}

void ClientPlayerEntity::sendMovementPackets(IntegratedClient& network) {
    const double deltaX = x_ - lastReportedX_;
    const double deltaY = y_ - lastReportedY_;
    const double deltaZ = z_ - lastReportedZ_;
    const bool moved = deltaX * deltaX + deltaY * deltaY + deltaZ * deltaZ >
                       kMovementPacketThresholdSquared;
    const bool rotated = yaw_ != lastReportedYaw_ || pitch_ != lastReportedPitch_;
    const bool periodicUpdate = ++ticksSincePositionPacket_ >= kPositionPacketInterval;
    const bool changePosition = moved || periodicUpdate;
    const bool changeGroundState = onGround_ != lastReportedOnGround_;
    if (!changePosition && !rotated && !changeGroundState) return;

    network.sendPlayerMovement(x_, y_, z_, yaw_, pitch_, onGround_, changePosition, rotated);
    initializeMovementTracking();
}

void ClientPlayerEntity::setPositionFromServer(double x, double y, double z, float yaw, float pitch) {
    setPosition(x, y, z, yaw, pitch);
    resetVelocity();
    onGround_ = false;
    wasOnGround_ = false;
    limbDistance_ = 0.0f;
    initializeMovementTracking();
}

void ClientPlayerEntity::setSpectator(bool spectator) {
    if (spectator_ == spectator) return;
    spectator_ = spectator;
    resetVelocity();
    onGround_ = false;
    wasOnGround_ = false;
}

void ClientPlayerEntity::setGameMode(int gameMode) {
    creative_ = gameMode == 1;
    setSpectator(gameMode == 3);
    if (!creative_) {
        creativeFlying_ = false;
        velocity_.y = 0.0;
    }
}

void ClientPlayerEntity::adjustSpectatorSpeed(double scrollAmount) {
    if (scrollAmount == 0.0) return;
    const double steps = std::clamp(scrollAmount, -8.0, 8.0);
    spectatorSpeedMultiplier_ = std::clamp(spectatorSpeedMultiplier_ * std::pow(1.25, steps), 0.2, 20.0);
}

double ClientPlayerEntity::getSpectatorSpeedMultiplier() const {
    return spectatorSpeedMultiplier_;
}

void ClientPlayerEntity::applySuccessfulSprintAttack() {
    velocity_.x *= 0.6;
    velocity_.z *= 0.6;
    sprintToggled_ = false;
}

void ClientPlayerEntity::resetVelocity() { velocity_ = Math::Vec3d(); }

bool ClientPlayerEntity::isSprinting() const {
    const bool hasMovement = inputForward_ || inputBackward_ || inputLeft_ || inputRight_;
    return sprintToggled_ && hasMovement && !sneakDown_;
}
bool ClientPlayerEntity::isSneaking() const { return sneakDown_; }

void ClientPlayerEntity::initializeMovementTracking() {
    lastReportedX_ = x_;
    lastReportedY_ = y_;
    lastReportedZ_ = z_;
    lastReportedYaw_ = yaw_;
    lastReportedPitch_ = pitch_;
    lastReportedOnGround_ = onGround_;
    ticksSincePositionPacket_ = 0;
}

}