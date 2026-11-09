#pragma once

#include "client/ClientWorld.h"
#include "entity/PlayerEntity.h"
#include "util/math/Box.h"

namespace client {

class IntegratedClient;

class ClientPlayerEntity final : public ::PlayerEntity {
public:
    explicit ClientPlayerEntity(std::string name = "Player", std::int32_t id = 1);

    void setInput(bool forward, bool backward, bool left, bool right, bool jump,
                  bool sneaking, bool sprint);
    void tickMovement(const ClientWorld& world);
    void sendMovementPackets(IntegratedClient& network);
    void setPositionFromServer(double x, double y, double z, float yaw, float pitch);
    void setGameMode(int gameMode);
    void setSpectator(bool spectator);
    void adjustSpectatorSpeed(double scrollAmount);
    void applySuccessfulSprintAttack();
    double getSpectatorSpeedMultiplier() const;
    void initializeMovementTracking();
    void resetVelocity();
    bool isOnGround() const;
    bool isSprinting() const;
    bool isSneaking() const;
    Math::Box getBoundingBox() const;
    double getStandingEyeHeight() const;
    float getLimbAngle() const;
    float getLimbDistance() const;

private:
    Math::Vec3d velocity_;
    bool inputForward_ = false;
    bool inputBackward_ = false;
    bool inputLeft_ = false;
    bool inputRight_ = false;
    bool jumpDown_ = false;
    bool sneakDown_ = false;
    bool sprintDown_ = false;
    bool sprintToggled_ = false;
    bool sprintWasDown_ = false;
    bool spectator_ = false;
    bool creative_ = false;
    bool creativeFlying_ = false;
    bool jumpWasDown_ = false;
    int ticksSinceJumpPress_ = 100;
    double spectatorSpeedMultiplier_ = 1.0;
    bool onGround_ = false;
    bool wasOnGround_ = false;
    float limbAngle_ = 0.0f;
    float limbDistance_ = 0.0f;
    double lastReportedX_ = 0.0;
    double lastReportedY_ = 0.0;
    double lastReportedZ_ = 0.0;
    float lastReportedYaw_ = 0.0f;
    float lastReportedPitch_ = 0.0f;
    bool lastReportedOnGround_ = false;
    int ticksSincePositionPacket_ = 0;

    static constexpr double kWidth = 0.6;
    static constexpr double kHeight = 1.8;
    static constexpr double kStandingEyeHeight = kHeight * 0.85;
    static constexpr double kSneakingHeight = 1.5;
    static constexpr double kSneakingEyeHeight = 1.27;
    static constexpr double kGravity = 0.08;  // Java uses 0.08
    static constexpr double kJumpVelocity = 0.42;
    static constexpr double kAirDrag = 0.98;
    static constexpr double kHorizontalAirDrag = 0.91;
    static constexpr double kMoveAcceleration = 0.1;
    static constexpr double kAirMoveAcceleration = 0.02;
    // Java LivingEntity.travel water branch (isTouchingWater && !flying):
    // acceleration coefficient g=0.02, post-move drag f = 0.9 sprint / 0.8
    // walk on XZ and 0.8 on Y, slow sink -0.005/tick unless sprinting,
    // and swimUpward +0.04/tick while the jump key is held.
    static constexpr double kWaterMoveAcceleration = 0.02;
    static constexpr double kWaterDrag = 0.8;
    static constexpr double kWaterSprintDrag = 0.9;
    static constexpr double kWaterVerticalDrag = 0.8;
    static constexpr double kWaterSinkSpeed = 0.005;
    static constexpr double kSwimUpVelocity = 0.04;
    static constexpr double kMovementPacketThresholdSquared = 9.0e-4;
    static constexpr int kPositionPacketInterval = 20;
};

}