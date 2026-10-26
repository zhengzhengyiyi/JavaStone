#include "client/ClientPlayerEntity.h"
#include "client/IntegratedClient.h"

#include <cmath>
#include <utility>

namespace client {

ClientPlayerEntity::ClientPlayerEntity(std::string name, std::int32_t id)
    : ::PlayerEntity(std::move(name), id) {}

void ClientPlayerEntity::setInput(bool forward, bool backward, bool left, bool right, bool jump) {
    inputForward_ = forward;
    inputBackward_ = backward;
    inputLeft_ = left;
    inputRight_ = right;
    jumpDown_ = jump;
}

Math::Box ClientPlayerEntity::getBoundingBox() const {
    return Math::Box(x_ - kWidth * 0.5, y_, z_ - kWidth * 0.5,
                     x_ + kWidth * 0.5, y_ + kHeight, z_ + kWidth * 0.5);
}

double ClientPlayerEntity::getStandingEyeHeight() const { return kStandingEyeHeight; }
bool ClientPlayerEntity::isOnGround() const { return onGround_; }

void ClientPlayerEntity::tickMovement(const ClientWorld& world) {
    if (jumpDown_ && !jumpWasDown_ && onGround_) velocity_.y = kJumpVelocity;
    jumpWasDown_ = jumpDown_;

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

    const double acceleration = onGround_ ? kMoveAcceleration : kAirMoveAcceleration;
    velocity_.x += inputX * acceleration;
    velocity_.z += inputZ * acceleration;
    const ClientWorld::MoveResult movement = world.move(getBoundingBox(), velocity_);
    setPosition(x_ + movement.movement.x, y_ + movement.movement.y, z_ + movement.movement.z);
    onGround_ = movement.onGround;
    if (movement.horizontalCollision) {
        if (movement.movement.x != velocity_.x) velocity_.x = 0.0;
        if (movement.movement.z != velocity_.z) velocity_.z = 0.0;
    }
    const double friction = onGround_ ? kGroundFriction : 0.91;
    velocity_.x *= friction;
    velocity_.z *= friction;
    velocity_.y = (velocity_.y - kGravity) * kAirDrag;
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
    initializeMovementTracking();
}

void ClientPlayerEntity::resetVelocity() { velocity_ = Math::Vec3d(); }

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