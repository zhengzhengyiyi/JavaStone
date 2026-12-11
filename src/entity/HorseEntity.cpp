#include "entity/HorseEntity.h"
#include "entity/EntityType.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace entity {

namespace {

// Java ridden-horse travel (AbstractHorseEntity.travel, simplified): the
// rider's strafe input turns the horse, forward/back sets the gait speed.
// Steer values feed the shared velocity merge (terminal speed ~2.5x steer).
constexpr float TURN_DEGREES_PER_TICK = 10.0f;
constexpr double FORWARD_STEER = 0.08;
constexpr double BACKWARD_STEER = 0.04;
constexpr double JUMP_POWER = 0.5;

float wrapDegrees(float yaw) {
    while (yaw > 180.0f) yaw -= 360.0f;
    while (yaw < -180.0f) yaw += 360.0f;
    return yaw;
}

} // namespace

HorseEntity::HorseEntity(int typeId, std::int32_t id, double x, double y, double z)
    : PassiveAnimalEntity(typeId, id, x, y, z) {}

void HorseEntity::tickWithCollision(
    const std::function<bool(const Math::Box&)>& collides,
    const ai::AiContext& context) {
    // Ridden horses skip wander AI inside tickAi; collision/movement is
    // the shared PassiveAnimalEntity path driven by steer velocity.
    PassiveAnimalEntity::tickWithCollision(collides, context);
}

int HorseEntity::rollVariantInt(std::mt19937& random) {
    // Java HorseEntity: colour = random.nextInt(7), markings =
    // random.nextInt(5) packed as (color & 0xFF) | (markings << 8).
    std::uniform_int_distribution<int> colorDist(0, 6);
    std::uniform_int_distribution<int> markingDist(0, 4);
    return colorDist(random) | (markingDist(random) << 8);
}

void HorseEntity::setSaddled(bool saddled) {
    saddled_ = saddled;
    syncVariantString();
}

void HorseEntity::setArmorItemId(int itemId) {
    armorItemId_ = itemId;
    syncVariantString();
}

void HorseEntity::parseVariantFields() {
    const std::string& v = getVariant();
    if (v.empty()) return;
    std::istringstream in(v);
    std::string field;
    int fields[3] = {variantInt_, saddled_ ? 1 : 0, armorItemId_};
    for (int i = 0; i < 3 && std::getline(in, field, '/'); ++i) {
        try { fields[i] = std::stoi(field); } catch (...) {}
    }
    variantInt_ = fields[0];
    saddled_ = fields[1] != 0;
    armorItemId_ = fields[2];
}

void HorseEntity::syncVariantString() {
    setVariant(std::to_string(variantInt_) + "/" +
               (saddled_ ? "1" : "0") + "/" + std::to_string(armorItemId_));
}

void HorseEntity::setRiderInput(float sideways, float forward, bool jumping) {
    riderSideways_ = std::clamp(sideways, -1.0f, 1.0f);
    riderForward_ = std::clamp(forward, -1.0f, 1.0f);
    riderJumping_ = jumping;
}

void HorseEntity::addPassenger(std::int32_t entityId) {
    if (entityId < 0) return;
    if (std::find(passengerIds_.begin(), passengerIds_.end(), entityId) ==
        passengerIds_.end()) {
        passengerIds_.push_back(entityId);
    }
}

void HorseEntity::removePassenger(std::int32_t entityId) {
    passengerIds_.erase(
        std::remove(passengerIds_.begin(), passengerIds_.end(), entityId),
        passengerIds_.end());
}

bool HorseEntity::hasPassenger(std::int32_t entityId) const {
    return std::find(passengerIds_.begin(), passengerIds_.end(),
                     entityId) != passengerIds_.end();
}

void HorseEntity::getSeatPosition(double& x, double& y, double& z) const {
    // Java updatePassengerPosition for a single rider: sits on the saddle
    // ~0.8 of body height above the feet origin.
    const auto* type = getType();
    const double seatY = (type ? type->height : 1.6f) * 0.8;
    x = getX();
    y = getY() + seatY;
    z = getZ();
}

void HorseEntity::tickAi(const ai::AiContext& context) {
    if (!hasPassengers()) {
        PassiveAnimalEntity::tickAi(context);
        return;
    }
    // Java ridden AbstractHorseEntity.travel: strafe turns, forward/back
    // gait, jump on demand. Written as steer intent like the goals do.
    const float sideways = riderSideways_;
    const float forward = riderForward_;
    setSteerVelocity(0.0, 0.0);
    if (sideways != 0.0f) {
        float yaw = wrapDegrees(getYaw() + sideways * TURN_DEGREES_PER_TICK);
        faceYaw(yaw);
    }
    if (forward > 0.0f) {
        const double rad = getYaw() * static_cast<float>(M_PI / 180.0);
        // Forward = (-sin yaw, cos yaw) in xz (matches WanderAroundGoal's
        // atan2(-dx, dz) convention).
        setSteerVelocity(-std::sin(rad) * FORWARD_STEER * forward,
                         std::cos(rad) * FORWARD_STEER * forward);
    } else if (forward < 0.0f) {
        const double rad = getYaw() * static_cast<float>(M_PI / 180.0);
        setSteerVelocity(-std::sin(rad) * BACKWARD_STEER * -forward,
                         std::cos(rad) * BACKWARD_STEER * -forward);
    }
    if (riderJumping_) requestJumpPower(JUMP_POWER);
    (void)context;
}

void HorseEntity::faceYaw(float yaw) {
    setRotation(wrapDegrees(yaw), getPitch());
}

} // namespace entity
