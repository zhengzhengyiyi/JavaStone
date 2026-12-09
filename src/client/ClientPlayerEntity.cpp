#include "client/ClientPlayerEntity.h"
#include "client/IntegratedClient.h"
#include "client/StatusEffects.h"
#include "effect/StatusEffect.h"
#include "enchantment/Enchantment.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <utility>
#include "util/Logger.h"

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
    // Java PlayerEntity.POSE_DIMENSIONS: FALL_FLYING shrinks the box to
    // 0.6x0.6 (prone); sneak 0.6x1.5; standing 0.6x1.8.
    const double height = fallFlying_ ? kFallFlyingHeight
                        : sneakDown_ ? kSneakingHeight : kHeight;
    return Math::Box(x_ - kWidth * 0.5, y_, z_ - kWidth * 0.5,
                     x_ + kWidth * 0.5, y_ + height, z_ + kWidth * 0.5);
}

double ClientPlayerEntity::getStandingEyeHeight() const {
    // Java PlayerEntity.getActiveEyeHeight: FALL_FLYING/SWIMMING/SPIN_ATTACK
    // eye height is 0.4, sneak 1.27, standing 1.62.
    if (fallFlying_) return kFallFlyingEyeHeight;
    return sneakDown_ ? kSneakingEyeHeight : kStandingEyeHeight;
}
bool ClientPlayerEntity::isOnGround() const { return onGround_; }
float ClientPlayerEntity::getLimbAngle() const { return limbAngle_; }
float ClientPlayerEntity::getLimbDistance() const { return limbDistance_; }

// Java LivingEntity.swingHand + getHandSwingDuration: HASTE (or
// CONDUIT_POWER via StatusEffectUtil.hasHaste) shortens the swing to
// 6-(1+amp) ticks, MINING_FATIGUE lengthens it to 6+(1+amp)*2.
void ClientPlayerEntity::swingHand() {
    const int hasteAmp = std::max(
        ::client::StatusEffects::amplifier(effect::Id::HASTE),
        ::client::StatusEffects::amplifier(effect::Id::CONDUIT_POWER));
    const int fatigueAmp =
        ::client::StatusEffects::amplifier(effect::Id::MINING_FATIGUE);
    int duration = 6;
    if (hasteAmp >= 0) duration = 6 - (1 + hasteAmp);
    else if (fatigueAmp >= 0) duration = 6 + (1 + fatigueAmp) * 2;
    handSwingDuration_ = std::max(1, duration);
    handSwingTicks_ = handSwingDuration_;
}
// Same progress curve the renderer used when the counter lived in the
// screen: 0 at swing start rising toward 1 as the ticks run out.
float ClientPlayerEntity::getHandSwingProgress() const {
    return handSwingTicks_ > 0
        ? 1.0f - static_cast<float>(handSwingTicks_) /
                   static_cast<float>(handSwingDuration_)
        : 0.0f;
}

void ClientPlayerEntity::noteAttack() {
    lastAttackTime_ = std::chrono::steady_clock::now();
    hasAttacked_ = true;
}

float ClientPlayerEntity::attackCooldownProgress(float attackSpeed) const {
    // Java getAttackCooldownProgress(0): elapsed ticks since the last
    // attack over the charge time (20 / attackSpeed ticks), clamped 0..1.
    if (!hasAttacked_ || attackSpeed <= 0.0f) return 1.0f;
    const double chargeTicks = 20.0 / attackSpeed;
    const double elapsedTicks =
        std::chrono::duration<double>(
            std::chrono::steady_clock::now() - lastAttackTime_).count() * 20.0;
    return static_cast<float>(
        std::clamp((elapsedTicks + 0.5) / chargeTicks, 0.0, 1.0));
}

void ClientPlayerEntity::tickMovement(const ClientWorld& world) {
    if (handSwingTicks_ > 0) --handSwingTicks_;
    // Java LivingEntity.tickMovement: per-axis velocity components below
    // 0.003 are zeroed every tick before travel, so residual drift decays
    // to exactly zero instead of persisting forever.
    if (std::abs(velocity_.x) < 0.003) velocity_.x = 0.0;
    if (std::abs(velocity_.y) < 0.003) velocity_.y = 0.0;
    if (std::abs(velocity_.z) < 0.003) velocity_.z = 0.0;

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
    // Java LivingEntity.jump SETS velocity.y = jumpVelocity unconditionally
    // (setVelocity(x, f, z)) — it does not max() with the current vy.
    // Java: JUMP_BOOST adds 0.1 * (amplifier+1) to the jump velocity.
    const int jumpBoostAmp =
        ::client::StatusEffects::amplifier(effect::Id::JUMP_BOOST);
    const double jumpVelocity = kJumpVelocity +
        (jumpBoostAmp >= 0 ? 0.1 * (jumpBoostAmp + 1) : 0.0);
    if (jumpDown_ && onGround_) {
        velocity_.y = jumpVelocity;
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
    // Java LivingEntity.tickMovement: sidewaysSpeed/forwardSpeed are float
    // fields multiplied by 0.98f every tick right before travel() consumes
    // them — effective input magnitude is the FLOAT 0.98, not 0.98 double.
    inputX *= 0.98f;
    inputZ *= 0.98f;

    // Clear sprint toggle when no movement
    const bool hasMovement = inputForward_ || inputBackward_ || inputLeft_ || inputRight_;
    if (!hasMovement) {
        sprintToggled_ = false;
    }

    // Sprint when toggled AND there's movement. Java gates sprinting on
    // hungerManager.getFoodLevel() > 6 (or allowFlying in creative/
    // spectator) — dropping to 6 shanks or fewer stops the sprint.
    const bool canSprint = foodLevel_ > 6 || creative_ || spectator_;
    const bool isSprinting = sprintToggled_ && hasMovement && !sneakDown_ && canSprint;

    // Java LivingEntity.travel: water gets its own movement branch — much
    // weaker acceleration than land/air, and creative flight is exempt.
    const bool inWater = !(creative_ && creativeFlying_) &&
                         world.isTouchingWater(getBoundingBox());
    inWater_ = inWater;

    // Java ClientPlayerEntity.tickMovement: holding jump while falling
    // with a usable elytra in the chest slot sends START_FALL_FLYING; the
    // server then owns flag 7 and the travel() glide branch below engages.
    // The local flag is set optimistically — the server validates the same
    // chest slot, so both sides agree within a tick.
    if (jumpDown_ && !isSprinting && !onGround_ && velocity_.y < 0.0 &&
        !fallFlying_ && !(creative_ && creativeFlying_) &&
        fallFlyingCheck_ && fallFlyingCheck_()) {
        fallFlying_ = true;
        if (fallFlyingStartCallback_) fallFlyingStartCallback_();
    }

    // Java FireworkEntity attached tick: life counts down every tick (even
    // after landing — the burst still fires at the player's position), and
    // every second tick emits the FIREWORK trail particle while alive.
    if (rocketLife_ > 0) {
        --rocketLife_;
        if ((rocketLife_ & 1) == 0 && fireworkTrailCallback_) {
            fireworkTrailCallback_(x_, y_ - 0.3, z_,
                                   velocity_.x, velocity_.y, velocity_.z);
        }
        if (rocketLife_ <= 0 && fireworkBurstCallback_) {
            fireworkBurstCallback_(x_, y_ + 0.5, z_, rocketExplosions_);
            rocketExplosions_.clear();
        }
    }

    // Java LivingEntity.travel isFallFlying branch (reached only out of
    // water/lava — those branches win above): replaces the normal
    // acceleration/move/gravity path entirely.
    if (fallFlying_ && !inWater) {
        const double pitchRadians = pitch_ * (M_PI / 180.0);
        const double pitchCos = std::cos(pitchRadians);
        // getRotationVector: (-sin(yaw)*cos(pitch), -sin(pitch), cos(yaw)*cos(pitch))
        const double lookX = -std::sin(yawRadians) * pitchCos;
        const double lookY = -std::sin(pitchRadians);
        const double lookZ = std::cos(yawRadians) * pitchCos;
        const double lookHoriz = std::sqrt(lookX * lookX + lookZ * lookZ);
        const double speedHoriz =
            std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
        const double lookLen =
            std::sqrt(lookX * lookX + lookY * lookY + lookZ * lookZ);
        // Attached-rocket boost (Java FireworkEntity wasShotByEntity):
        // velocity approaches 1.5x look speed — vel*0.5 + look*0.85 net.
        if (rocketLife_ > 0) {
            velocity_.x += lookX * 0.1 + (lookX * 1.5 - velocity_.x) * 0.5;
            velocity_.y += lookY * 0.1 + (lookY * 1.5 - velocity_.y) * 0.5;
            velocity_.z += lookZ * 0.1 + (lookZ * 1.5 - velocity_.z) * 0.5;
        }
        // Java LivingEntity.travel: k = horizontal speed BEFORE the glide
        // math — the baseline the post-collision speed is compared to.
        const double glideSpeedBefore =
            std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
        float glideFactor = static_cast<float>(pitchCos);
        glideFactor = static_cast<float>(
            glideFactor * (glideFactor * std::min(1.0, lookLen / 0.4)));
        velocity_.y += kGravity * (-1.0 + static_cast<double>(glideFactor) * 0.75);
        if (velocity_.y < 0.0 && lookHoriz > 0.0) {
            const double m = velocity_.y * -0.1 * glideFactor;
            velocity_.x += lookX * m / lookHoriz;
            velocity_.y += m;
            velocity_.z += lookZ * m / lookHoriz;
        }
        if (pitchRadians < 0.0 && lookHoriz > 0.0) {
            const double m = speedHoriz * (-std::sin(pitchRadians)) * 0.04;
            velocity_.x += -lookX * m / lookHoriz;
            velocity_.y += m * 3.2;
            velocity_.z += -lookZ * m / lookHoriz;
        }
        if (lookHoriz > 0.0) {
            velocity_.x += (lookX / lookHoriz * speedHoriz - velocity_.x) * 0.1;
            velocity_.z += (lookZ / lookHoriz * speedHoriz - velocity_.z) * 0.1;
        }
        velocity_.x *= 0.99;
        velocity_.y *= 0.98;
        velocity_.z *= 0.99;
        const double glidePrevX = x_;
        const double glidePrevZ = z_;
        const ClientWorld::MoveResult movement =
            world.move(getBoundingBox(), velocity_, 0.6, onGround_);
        setPosition(x_ + movement.movement.x, y_ + movement.movement.y,
                    z_ + movement.movement.z);
        onGround_ = movement.onGround;
        // Java LivingEntity.travel: onGround clears flag 7 server-side;
        // the client mirrors it locally and the server clears on the
        // onGround movement packet.
        if (onGround_) fallFlying_ = false;
        if (movement.horizontalCollision) {
            if (movement.movement.x != velocity_.x) velocity_.x = 0.0;
            if (movement.movement.z != velocity_.z) velocity_.z = 0.0;
            // Java LivingEntity.travel FLY_INTO_WALL: o = speed lost to
            // the collision * 10 - 3; damage when positive. The server
            // has no velocity so the client reports the computed amount.
            const double glideSpeedAfter =
                std::sqrt(velocity_.x * velocity_.x + velocity_.z * velocity_.z);
            const float wallDamage = static_cast<float>(
                (glideSpeedBefore - glideSpeedAfter) * 10.0 - 3.0);
            if (wallDamage > 0.0f && elytraWallHitCallback_)
                elytraWallHitCallback_(wallDamage);
        }
        const double glideDX = x_ - glidePrevX;
        const double glideDZ = z_ - glidePrevZ;
        limbDistance_ += (static_cast<float>(std::min(1.0,
            std::sqrt(glideDX * glideDX + glideDZ * glideDZ) * 4.0)) -
            limbDistance_) * 0.4f;
        limbAngle_ += limbDistance_;
        return;
    }

    const bool wasOnGround = onGround_;
    // p = slipperiness of the block below feet (Java BlockPos at y1-1).
    const double slipperiness = world.getGroundSlipperiness(getBoundingBox());
    // Friction factor f applied to XZ velocity after move():
    // onGround ? p*0.91 : 0.91.
    // Java computes slipperiness p, the method_18802 speed and the f
    // friction factor in FLOAT (LivingEntity.travel locals are floats).
    const float pF = static_cast<float>(slipperiness);
    const float groundFactorF =
        wasOnGround ? pF * 0.91f : 0.91f;
    const double groundFactor = groundFactorF;
    // Java LivingEntity.method_18802(p) divides by p^3 — the RAW
    // slipperiness, not the friction factor. For normal blocks p=0.6 so
    // 0.21600002/p^3 == 1.0 and ground accel is exactly movementSpeed
    // (0.1 walk / 0.13 sprint). Ice (0.98) and slime get their own values.
    // Air control is a flat 0.02 and is NOT affected by sprint.
    //
    // OLD (exact vanilla):
    // double acceleration;
    // if (inWater) {
    //     acceleration = kWaterMoveAcceleration;
    // } else if (wasOnGround) {
    //     const double movementSpeed =
    //         kMovementSpeed * (isSprinting ? kSprintSpeedMultiplier : 1.0);
    //     acceleration = movementSpeed * 0.21600002 /
    //                   (slipperiness * slipperiness * slipperiness);
    // } else {
    //     acceleration = kAirMoveAcceleration;
    // }
    // Vanilla-exact speed: anticheats (Grim/Vulcan/Intave) simulate real
    // physics, so ANY deviation — faster OR slower — desyncs our predicted
    // position from theirs and gets flagged. kSpeedScale stays 1.0.
    constexpr double kSpeedScale = 1.0;
    // Java StatusEffects MOVEMENT_SPEED attribute modifiers (MULTIPLY_TOTAL):
    // SPEED +20%/level, SLOWNESS -15%/level, summed inside one factor.
    // Only scales the ground movementSpeed attribute (method_18802) —
    // air control stays the flat 0.02 like vanilla.
    float speedEffectFactor = 1.0f;
    {
        const int speedAmp =
            ::client::StatusEffects::amplifier(effect::Id::SPEED);
        const int slowAmp =
            ::client::StatusEffects::amplifier(effect::Id::SLOWNESS);
        if (speedAmp >= 0) speedEffectFactor += 0.2f * (speedAmp + 1);
        if (slowAmp >= 0) speedEffectFactor -= 0.15f * (slowAmp + 1);
        speedEffectFactor = std::max(0.0f, speedEffectFactor);
        if (speedEffectFactor != 1.0f) {
            static bool fxLogged = false;
            if (!fxLogged) {
                fxLogged = true;
                ::util::Logger::info("Fx", "client speed factor=" +
                    std::to_string(speedEffectFactor));
            }
        }
    }
    // Java LivingEntity.travel water branch: DEPTH_STRIDER (max level
    // across armor, capped at 3, halved while airborne) blends the XZ
    // drag f toward 0.54600006 and acceleration g toward movementSpeed;
    // DOLPHINS_GRACE then pins f to 0.96.
    double waterDragXZ = isSprinting ? kWaterSprintDrag : kWaterDrag;
    double acceleration;
    if (inWater) {
        float depthStrider = static_cast<float>(
            equipmentEnchantLevel(static_cast<int>(enchantment::DEPTH_STRIDER)));
        depthStrider = std::min(depthStrider, 3.0f);
        if (!wasOnGround) depthStrider *= 0.5f;
        double waterAccel = kWaterMoveAcceleration;
        if (depthStrider > 0.0f) {
            const double blend = depthStrider / 3.0;
            waterDragXZ += (0.54600006 - waterDragXZ) * blend;
            waterAccel += (kMovementSpeed - waterAccel) * blend;
        }
        if (::client::StatusEffects::has(effect::Id::DOLPHINS_GRACE))
            waterDragXZ = 0.96;
        acceleration = waterAccel;
    } else if (wasOnGround) {
        // Java method_18802 is float math: movementSpeed(float attr) *
        // (0.21600002f / p^3). Replicate the float rounding exactly.
        const float speedF = static_cast<float>(
            kMovementSpeed * (isSprinting ? kSprintSpeedMultiplier : 1.0) *
            kSpeedScale * speedEffectFactor);
        acceleration = static_cast<double>(
            speedF * (0.21600002f / (pF * pF * pF)));
    } else {
        // Java PlayerEntity.tickMovement: field_6281 = 0.02f, then
        // field_6281 = (float)((double)field_6281 + 0.005999999865889549)
        // while sprinting — the bonus is added in DOUBLE and cast back to
        // float, which rounds differently than a float 0.006f literal.
        float airAccelF = 0.02f;
        if (isSprinting) {
            airAccelF = static_cast<float>(
                static_cast<double>(airAccelF) + 0.005999999865889549);
        }
        acceleration = airAccelF;
    }
    velocity_.x += inputX * acceleration;
    velocity_.z += inputZ * acceleration;
    if (creative_ && creativeFlying_) {
        // Java flying travel eases velocity toward the input-driven
        // speed instead of overwriting it — knockback/explosion impulses
        // must survive or creative flyers would be explosion-proof.
        const double flyY =
            ((jumpDown_ ? 1.0 : 0.0) - (sneakDown_ ? 1.0 : 0.0)) * 0.25;
        velocity_.y += (flyY - velocity_.y) * 0.4;
    }
    Math::Vec3d movementVelocity = velocity_;
    if (sneakDown_ && (onGround_ || world.hasSupport(getBoundingBox()))) {
        movementVelocity = world.adjustMovementForSneaking(getBoundingBox(), movementVelocity);
        velocity_.x = movementVelocity.x;
        velocity_.z = movementVelocity.z;
    }
    const double previousX = x_;
    const double previousZ = z_;
    // Java Entity.stepHeight = 0.6: auto-step onto slabs/stairs/carpet while
    // on the ground — without it every step edge diverges from the server.
    // Java Entity.stepHeight = 0.6 is constant for players; whether stepping
    // actually applies is decided inside move() by the collision state.
    const ClientWorld::MoveResult movement =
        world.move(getBoundingBox(), movementVelocity, 0.6, wasOnGround);
    setPosition(x_ + movement.movement.x, y_ + movement.movement.y, z_ + movement.movement.z);
    onGround_ = movement.onGround;
    // TEMP DEBUG: detect move() producing a penetrating position.
    // if (world.doesNotCollide(getBoundingBox())) {
    //     static int clipLog = 0;
    //     if (clipLog++ < 60) {
    //         const Math::Box& cb = getBoundingBox();
    //         std::fprintf(stderr,
    //             "[ClipDbg] pos=(%.10f,%.10f,%.10f) box=(%.10f,%.10f,%.10f)-(%.10f,%.10f,%.10f) "
    //             "vel=(%.3f,%.3f,%.3f) mv=(%.10f,%.10f,%.10f) og=%d vcol=%d hcol=%d\n",
    //             x_, y_, z_, cb.x1, cb.y1, cb.z1, cb.x2, cb.y2, cb.z2,
    //             velocity_.x, velocity_.y, velocity_.z,
    //             movement.movement.x, movement.movement.y, movement.movement.z,
    //             movement.onGround ? 1 : 0,
    //             movement.verticalCollision ? 1 : 0,
    //             movement.horizontalCollision ? 1 : 0);
    //     }
    // }
    // Java Entity.move zeroes velocity per-axis only when that axis's
    // movement was blocked by collision; vanilla never zeroes Y on landing,
    // so fall speed accumulates while standing. We deliberately deviate:
    // velocity.y is reset while onGround_ (see the gravity step below) so
    // walking off a ledge starts the fall from ~0 instead of terminal speed.
    if (movement.horizontalCollision) {
        if (movement.movement.x != movementVelocity.x) velocity_.x = 0.0;
        if (movement.movement.z != movementVelocity.z) velocity_.z = 0.0;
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
        // Java travel water branch: velocity *= (f, 0.8, f) where f is
        // 0.9 sprint / 0.8 walk — depth strider and dolphins grace were
        // already blended into waterDragXZ above.
        // Java ClientPlayerEntity: sneaking while touching water calls
        // method_6093 — a steady -0.04/tick descent.
        if (sneakDown_) velocity_.y -= 0.04;
        velocity_.x *= waterDragXZ;
        velocity_.z *= waterDragXZ;
        velocity_.y *= kWaterVerticalDrag;
        if (!isSprinting) velocity_.y -= kWaterSinkSpeed;
    } else {
        velocity_.x *= groundFactor;
        velocity_.z *= groundFactor;
        // Java LivingEntity.travel applies gravity every tick — even while
        // standing on the ground — and Entity.move never clears Y on
        // landing, so vanilla vy converges to ~-3.9 and a walk-off drops at
        // terminal speed on the first tick. Deviation: while onGround_ we
        // reset vy to a single tick of gravity so falls start slow and
        // accelerate normally. The reset value must stay < 0 —
        // ClientWorld::move only reports onGround when the downward move
        // is blocked by collision. Creative flight is exempt.
        // Java LivingEntity.travel: SLOW_FALLING drops gravity to 0.01
        // while descending; LEVITATION replaces gravity with a spring
        // toward 0.05*(amp+1) upward velocity (fallDistance reset there
        // too — the server mirrors it for fall damage).
        const int levitationAmp =
            ::client::StatusEffects::amplifier(effect::Id::LEVITATION);
        const bool slowFalling =
            ::client::StatusEffects::has(effect::Id::SLOW_FALLING);
        if (creative_ && creativeFlying_) {
            if (movement.verticalCollision) velocity_.y = 0.0;
        } else if (levitationAmp >= 0) {
            const double target = 0.05 * (levitationAmp + 1);
            velocity_.y = (velocity_.y + (target - velocity_.y) * 0.2) *
                          kAirDrag;
        } else {
            const double gravity =
                (slowFalling && velocity_.y <= 0.0) ? 0.01 : kGravity;
            if (onGround_) {
                velocity_.y = -gravity * kAirDrag;
            } else if (world.isGroundBlockLoaded(getBoundingBox())) {
                velocity_.y = (velocity_.y - gravity) * kAirDrag;
            } else {
                velocity_.y = (y_ > 0.0 ? -0.1 : 0.0) * kAirDrag;
            }
        }
    }

    const double deltaX = x_ - previousX;
    const double deltaZ = z_ - previousZ;
    limbDistance_ += (static_cast<float>(std::min(1.0, std::sqrt(deltaX * deltaX + deltaZ * deltaZ) * 4.0)) - limbDistance_) * 0.4f;
    limbAngle_ += limbDistance_;
}

void ClientPlayerEntity::useFireworkRocket(const inventory::ItemStack& stack) {
    // Java FireworkEntity(World, ItemStack, LivingEntity): only meaningful
    // while the shooter is fall flying (the boost branch checks it every
    // tick anyway — gating here just avoids a dead entity).
    if (!fallFlying_ || stack.isEmpty()) return;
    int flight = std::clamp(stack.fireworkFlight, 0, 3);
    // lifeTime = 10 * (1 + Flight) + rand(6) + rand(7) ticks.
    std::uniform_int_distribution<int> dist6(0, 5);
    std::uniform_int_distribution<int> dist7(0, 6);
    rocketLife_ = 10 * (1 + flight) + dist6(fireworkRng_) + dist7(fireworkRng_);
    rocketExplosions_ = stack.fireworkExplosions;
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

    ++movementPacketsSent_;
    network.sendPlayerMovement(x_, y_, z_, yaw_, pitch_, onGround_, changePosition, rotated);
    // Java ClientPlayerEntity.sendMovementPackets updates its "last" fields
    // selectively: position fields + the 20-tick counter only when a position
    // packet went out, rotation fields only when look changed. Resetting
    // everything on every packet (the old behavior) starved the periodic
    // position update whenever the camera kept moving.
    if (changePosition) {
        lastReportedX_ = x_;
        lastReportedY_ = y_;
        lastReportedZ_ = z_;
        ticksSincePositionPacket_ = 0;
    }
    if (rotated) {
        lastReportedYaw_ = yaw_;
        lastReportedPitch_ = pitch_;
    }
    lastReportedOnGround_ = onGround_;
}

void ClientPlayerEntity::setPositionFromServer(double x, double y, double z, float yaw, float pitch, int flags) {
    // Position corrections still apply, but the server's yaw/pitch are
    // ignored — otherwise every rubber-band correction snaps the camera
    // back and it feels like you can't turn your head.
    // (void)yaw;
    // (void)pitch;
    // Java ClientPlayNetworkHandler.onPlayerPositionLook + Entity.
    // updatePositionAndAngles: flagged axes (Flag.X=1, Y=2, Z=4, Y_ROT=8,
    // X_ROT=16) are DELTAS added to the current value; unflagged axes are
    // absolute AND zero that velocity component. onGround is NOT reset —
    // the old code forced airborne state after every correction, which
    // made ground movement simulate with air physics and desynced from
    // the server during rubber-band loops.
    if (flags & 0x01) {
        x += x_;
    } else {
        velocity_.x = 0.0;
    }
    if (flags & 0x02) {
        y += y_;
    } else {
        velocity_.y = 0.0;
    }
    if (flags & 0x04) {
        z += z_;
    } else {
        velocity_.z = 0.0;
    }
    setPosition(x, y, z);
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

void ClientPlayerEntity::setVelocityClient(double x, double y, double z) {
    velocity_ = Math::Vec3d(x, y, z);
}

void ClientPlayerEntity::addVelocity(double x, double y, double z) {
    velocity_.x += x;
    velocity_.y += y;
    velocity_.z += z;
}

void ClientPlayerEntity::takeKnockback(double dirX, double dirZ,
                                       double speed) {
    // Java LivingEntity.takeKnockback: normalize the attacker delta,
    // scale by speed, then velocity = vel/2 - dir*speed horizontally and
    // vel.y/2 + speed (capped 0.4) vertically while on the ground.
    const double len = std::hypot(dirX, dirZ);
    if (len < 1.0e-4 || speed <= 0.0) return;
    const double kx = dirX / len * speed;
    const double kz = dirZ / len * speed;
    velocity_.x = velocity_.x * 0.5 - kx;
    velocity_.y = onGround_
        ? std::min(0.4, velocity_.y * 0.5 + speed)
        : velocity_.y;
    velocity_.z = velocity_.z * 0.5 - kz;
}

bool ClientPlayerEntity::isSprinting() const {
    const bool hasMovement = inputForward_ || inputBackward_ || inputLeft_ || inputRight_;
    const bool canSprint = foodLevel_ > 6 || creative_ || spectator_;
    return sprintToggled_ && hasMovement && !sneakDown_ && canSprint;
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