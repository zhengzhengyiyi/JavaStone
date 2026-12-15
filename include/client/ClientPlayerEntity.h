#pragma once

#include "client/ClientWorld.h"
#include "entity/PlayerEntity.h"
#include "inventory/ItemStack.h"
#include "util/math/Box.h"

#include <chrono>
#include <functional>
#include <random>
#include <vector>

namespace client {

class IntegratedClient;

class ClientPlayerEntity final : public ::PlayerEntity {
public:
    explicit ClientPlayerEntity(std::string name = "Player", std::int32_t id = 1);

    void setInput(bool forward, bool backward, bool left, bool right, bool jump,
                  bool sneaking, bool sprint);
    void tickMovement(const ClientWorld& world);
    void sendMovementPackets(IntegratedClient& network);
    std::uint64_t movementPacketsSent() const { return movementPacketsSent_; }
    void setPositionFromServer(double x, double y, double z, float yaw, float pitch, int flags = 0);
    // Java EnchantmentHelper.getEquipmentLevel: armor enchant lookup used
    // by movement code (depth strider). Wired by the screen to the local
    // inventory; absent provider means level 0.
    void setEquipmentEnchantProvider(std::function<int(int enchId)> fn) {
        equipmentEnchantProvider_ = std::move(fn);
    }
    int equipmentEnchantLevel(int enchId) const {
        return equipmentEnchantProvider_ ? equipmentEnchantProvider_(enchId) : 0;
    }
    void setGameMode(int gameMode);
    void setSpectator(bool spectator);
    // Java ClientPlayerEntity hunger gate: sprint requires foodLevel > 6
    // (or allowFlying — creative/spectator). Synced via HealthUpdate.
    void setFoodLevel(int foodLevel) { foodLevel_ = foodLevel; }
    int getFoodLevel() const { return foodLevel_; }
    void adjustSpectatorSpeed(double scrollAmount);
    void applySuccessfulSprintAttack();
    double getSpectatorSpeedMultiplier() const;
    void initializeMovementTracking();
    void resetVelocity();
    // Java LivingEntity.setVelocityClient: server-authoritative velocity
    // (EntityVelocityUpdateS2CPacket — knockback, fireballs, etc.).
    void setVelocityClient(double x, double y, double z);
    // Java ClientPlayNetworkHandler.onExplosion: explosion playerVelocity is
    // ADDED to the current velocity, unlike setVelocityClient which replaces.
    void addVelocity(double x, double y, double z);
    // Java LivingEntity.takeKnockback: dirX/dirZ is the attacker-minus-
    // victim delta (already jittered server-side); the velocity is
    // halved and pushed away from the attacker, with an upward pop when
    // grounded.
    void takeKnockback(double dirX, double dirZ, double speed);
    bool isOnGround() const;
    // Java Entity.isInFluid(WATER)-ish: set each tickMovement from
    // ClientWorld::isTouchingWater — used for dig-speed penalties.
    bool isInWater() const { return inWater_; }
    bool isSprinting() const;
    bool isSneaking() const;
    // Raw movement inputs (Java ClientPlayerEntity input flags) — the
    // boat rider reads these to paddle/steer the vehicle.
    bool inputForward() const { return inputForward_; }
    bool inputBackward() const { return inputBackward_; }
    bool inputLeft() const { return inputLeft_; }
    bool inputRight() const { return inputRight_; }
    bool jumpDown() const { return jumpDown_; }
    // Java PlayerEntity.lastAttackedTicks + getAttackCooldownProgress:
    // client-side prediction of the attack-charge meter shown by the
    // crosshair/hotbar attack indicator. attackSpeed is the held item's
    // ATTACK_SPEED attribute (combatAttributesForItem).
    void noteAttack();
    float attackCooldownProgress(float attackSpeed) const;
    // Java LivingEntity.hurtTime: red damage flash while > 0. Set by
    // EntityStatusS2CPacket hurt statuses or a HealthUpdate health drop;
    // tickHurtTime counts it down once per client tick.
    void triggerHurt() { hurtTime_ = 10; }
    bool isHurt() const { return hurtTime_ > 0; }
    void tickHurtTime() { if (hurtTime_ > 0) --hurtTime_; }
    // Java LivingEntity.swingHand / handSwingTicks: arm-swing animation
    // state, triggered by the interaction manager on attacks/item use.
    void swingHand();
    float getHandSwingProgress() const;
    bool isCreativeFlying() const { return creativeFlying_; }
    // Java ClientPlayerEntity.abilities.flying from PlayerAbilitiesS2CPacket:
    // the server is authoritative for the flying state.
    void setCreativeFlying(bool flying) { creativeFlying_ = flying; }
    bool isCreative() const { return creative_; }
    // Java LivingEntity flag 7 / isFallFlying: elytra glide state. Set
    // locally when the jump-off-a-cliff condition fires (the server
    // validates via START_FALL_FLYING and mirrors the flag through
    // movement onGround updates); cleared on landing.
    bool isFallFlying() const { return fallFlying_; }
    void setFallFlying(bool fallFlying) { fallFlying_ = fallFlying; }
    // Java ClientPlayerEntity.tickMovement elytra check: provider reports
    // whether the chest slot holds a usable elytra (wired to the inventory
    // by the screen); startCallback sends ClientCommandC2SPacket
    // START_FALL_FLYING to the server.
    void setFallFlyingHooks(std::function<bool()> usableCheck,
                            std::function<void()> startCallback) {
        fallFlyingCheck_ = std::move(usableCheck);
        fallFlyingStartCallback_ = std::move(startCallback);
    }
    // Java FireworkItem.use while fall flying: attaches a FireworkEntity
    // whose lifeTime = 10*(1+Flight) + rand(6) + rand(7) ticks. Each tick it
    // boosts velocity toward 1.5x look speed; on expiry it bursts.
    void useFireworkRocket(const inventory::ItemStack& stack);
    // Client-side firework visuals (Java FireworkEntity trail particle +
    // handleStatus(17) burst). Wired by the screen to its particle sim.
    void setFireworkCallbacks(
        std::function<void(double, double, double, double, double, double)> trail,
        std::function<void(double, double, double,
                           const std::vector<inventory::FireworkExplosion>&)> burst) {
        fireworkTrailCallback_ = std::move(trail);
        fireworkBurstCallback_ = std::move(burst);
    }
    // Java LivingEntity.travel isFallFlying: a horizontal collision that
    // kills (speedBefore - speedAfter)*10 - 3 > 0 of horizontal speed
    // deals FLY_INTO_WALL damage server-side. The client detects the
    // collision (server has no velocity) and reports the amount; wired
    // to a ClientCommandC2SPacket by the screen.
    void setElytraWallHitCallback(std::function<void(float)> callback) {
        elytraWallHitCallback_ = std::move(callback);
    }
    const Math::Vec3d& getVelocity() const { return velocity_; }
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
    int foodLevel_ = 20;
    bool creativeFlying_ = false;
    bool jumpWasDown_ = false;
    int ticksSinceJumpPress_ = 100;
    double spectatorSpeedMultiplier_ = 1.0;
    bool onGround_ = false;
    bool wasOnGround_ = false;
    bool inWater_ = false;
    // Java LivingEntity.hurtTime (damage flash timer).
    int hurtTime_ = 0;
    // Java LivingEntity flag 7 (isFallFlying) — elytra glide state.
    bool fallFlying_ = false;
    std::function<bool()> fallFlyingCheck_;
    std::function<void()> fallFlyingStartCallback_;
    // Attached firework rocket (Java FireworkEntity wasShotByEntity):
    // rocketLife_ ticks remaining, rocketExplosions_ the burst payload.
    int rocketLife_ = 0;
    std::vector<inventory::FireworkExplosion> rocketExplosions_;
    std::mt19937 fireworkRng_{std::random_device{}()};
    std::function<void(double, double, double, double, double, double)>
        fireworkTrailCallback_;
    std::function<void(float)> elytraWallHitCallback_;
    std::function<void(double, double, double,
                       const std::vector<inventory::FireworkExplosion>&)>
        fireworkBurstCallback_;
    // Java LivingEntity.handSwingTicks: >0 while the arm swing anim plays.
    int handSwingTicks_ = 0;
    // Java getHandSwingDuration result for the current swing (haste/
    // fatigue modify it).
    int handSwingDuration_ = 6;
    // Java PlayerEntity.lastAttackedTicks (steady-clock equivalent).
    std::chrono::steady_clock::time_point lastAttackTime_{};
    bool hasAttacked_ = false;
    float limbAngle_ = 0.0f;
    float limbDistance_ = 0.0f;
    double lastReportedX_ = 0.0;
    double lastReportedY_ = 0.0;
    double lastReportedZ_ = 0.0;
    float lastReportedYaw_ = 0.0f;
    float lastReportedPitch_ = 0.0f;
    bool lastReportedOnGround_ = false;
    std::function<int(int enchId)> equipmentEnchantProvider_;
    int ticksSincePositionPacket_ = 0;
    // Diagnostic: total movement packets handed to the network layer.
    std::uint64_t movementPacketsSent_ = 0;

    static constexpr double kWidth = 0.6;
    static constexpr double kHeight = 1.8;
    static constexpr double kStandingEyeHeight = kHeight * 0.85;
    static constexpr double kSneakingHeight = 1.5;
    static constexpr double kSneakingEyeHeight = 1.27;
    // Java EntityDimensions.changing(0.6, 0.6) for FALL_FLYING.
    static constexpr double kFallFlyingHeight = 0.6;
    static constexpr double kFallFlyingEyeHeight = 0.4;
    static constexpr double kGravity = 0.08;  // Java uses 0.08
    // Java LivingEntity.getJumpVelocity() returns the float 0.42f.
    static constexpr double kJumpVelocity = 0.42f;
    // Java LivingEntity.travel applies vertical drag as the FLOAT 0.98f.
    static constexpr double kAirDrag = 0.98f;
    static constexpr double kHorizontalAirDrag = 0.91;
    // Java LivingEntity.movementSpeed attribute base value for players.
    static constexpr double kMovementSpeed = 0.1;
    // Java LivingEntity sprint speed boost: MULTIPLY_TOTAL +0.3.
    static constexpr double kSprintSpeedMultiplier = 1.3;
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