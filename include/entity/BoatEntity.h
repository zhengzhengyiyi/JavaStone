#pragma once

#include "entity/PassiveAnimalEntity.h"

namespace entity {

/**
 * BoatEntity — Java's net.minecraft.entity.vehicle.BoatEntity.
 *
 * A passenger vehicle, not a living mob: no AI goals, health-based damage
 * is replaced by Java's damage-wobble accumulation (each hit adds
 * amount*10; the boat breaks past 40). Physics mirrors Java's
 * updateVelocity/updatePaddles: water buoyancy + paddle thrust driven by
 * the rider's inputs (setInputs, sent implicitly via VehicleMove packets).
 *
 * `boatType_` is the wood name ("oak", "spruce", ...) — it selects the
 * entity texture like Java's BoatEntity.Type and the dropped item.
 * Passengers are tracked by entity id (the local player is id 1).
 */
class BoatEntity final : public PassiveAnimalEntity {
public:
    BoatEntity(int typeId, std::int32_t id, double x, double y, double z);

    void tick() override;
    void tickWithCollision(const std::function<bool(const Math::Box&)>& collides,
                           const ai::AiContext& context = {}) override;

    // Java BoatEntity.Type name ("oak" ... "dark_oak").
    const std::string& getBoatType() const { return boatType_; }
    void setBoatType(const std::string& type) { boatType_ = type; }

    // Java BoatEntity.setInputs — rider's paddle intents, applied during
    // tickWithCollision like updatePaddles. Client-side prediction only;
    // the server accepts positions via VehicleMoveC2SPacket.
    void setInputs(bool pressingLeft, bool pressingRight,
                   bool pressingForward, bool pressingBack) {
        pressingLeft_ = pressingLeft;
        pressingRight_ = pressingRight;
        pressingForward_ = pressingForward;
        pressingBack_ = pressingBack;
    }

    // Java LEFT/RIGHT_PADDLE_MOVING tracked data (BoatPaddleStateC2SPacket).
    void setPaddleMovings(bool left, bool right) {
        paddleMoving_[0] = left;
        paddleMoving_[1] = right;
    }
    bool isPaddleMoving(int paddle) const {
        return paddle >= 0 && paddle < 2 && paddleMoving_[paddle];
    }
    float getPaddlePhase(int paddle) const {
        return paddle >= 0 && paddle < 2 ? paddlePhase_[paddle] : 0.0f;
    }

    // Java Entity passengers (single-rider boats in practice).
    void addPassenger(std::int32_t entityId);
    void removePassenger(std::int32_t entityId);
    bool hasPassengers() const { return !passengerIds_.empty(); }
    bool hasPassenger(std::int32_t entityId) const;
    std::int32_t getPrimaryPassenger() const {
        return passengerIds_.empty() ? -1 : passengerIds_.front();
    }
    const std::vector<std::int32_t>& getPassengerIds() const {
        return passengerIds_;
    }

    // Java BoatEntity.damage: no health pool — hits accumulate wobble
    // strength and the boat breaks past 40 (drops the boat item).
    bool damage(float amount) override;

    // Seat position for the rider (Java updatePassengerPosition):
    // mounted height offset ~0.4 above the hull origin.
    void getSeatPosition(double& x, double& y, double& z) const;

private:
    bool checkInWater(const ai::AiContext& context) const;
    bool hasPassengerPlayer() const;

    std::string boatType_ = "oak";
    std::vector<std::int32_t> passengerIds_;
    bool pressingLeft_ = false;
    bool pressingRight_ = false;
    bool pressingForward_ = false;
    bool pressingBack_ = false;
    bool paddleMoving_[2] = {false, false};
    float paddlePhase_[2] = {0.0f, 0.0f};
    float damageWobbleStrength_ = 0.0f;
    double yawVelocity_ = 0.0;
    double fallDistance_ = 0.0;
    bool inWater_ = false;
    // Hull dims for collision probes (width_/height_ are private to the
    // base class; Java BoatEntity is 1.375 x 0.5625).
    double boxWidth_ = 1.375;
    double boxHeight_ = 0.5625;
};

} // namespace entity
