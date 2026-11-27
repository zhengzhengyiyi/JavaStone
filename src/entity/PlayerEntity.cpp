#include "entity/PlayerEntity.h"

#include <algorithm>
#include <cmath>
#include <utility>

PlayerEntity::PlayerEntity(std::string name, std::int32_t id)
    : LivingEntity(id), name_(std::move(name)) {}

const std::string& PlayerEntity::getName() const { return name_; }
void PlayerEntity::setName(std::string name) { name_ = std::move(name); }

int PlayerEntity::getChunkX() const {
    const int blockX = getBlockX();
    return blockX >= 0 ? blockX / 16 : (blockX - 15) / 16;
}

int PlayerEntity::getChunkZ() const {
    const int blockZ = getBlockZ();
    return blockZ >= 0 ? blockZ / 16 : (blockZ - 15) / 16;
}

void PlayerEntity::look(double mouseDeltaX, double mouseDeltaY, double sensitivity, bool invertY) {
    // Java Mouse.updatePlayerRotation + Entity.changeLookDirection: the
    // sensitivity factor and 0.15 scale are applied in DOUBLE; only the
    // final yaw/pitch store is float. Keep the delta in double so repeated
    // small mouse movements don't accumulate float rounding differently
    // than vanilla.
    const double scaledSensitivity = sensitivity * 0.6 + 0.2;
    const double turnScale = scaledSensitivity * scaledSensitivity *
                             scaledSensitivity * 8.0 * 0.15;
    const double yawDelta = mouseDeltaX * turnScale;
    const double pitchDelta =
        mouseDeltaY * turnScale * (invertY ? -1.0 : 1.0);
    // Java Entity.changeLookDirection writes yaw/pitch DIRECTLY — yaw is
    // never wrapped (it grows unbounded like vanilla; only pitch clamps).
    // Routing through setRotation() would wrap yaw to [-180,180) every
    // call and lose float precision as |yaw| grows.
    yaw_ = static_cast<float>(static_cast<double>(yaw_) + yawDelta);
    pitch_ = std::clamp(
        static_cast<float>(static_cast<double>(pitch_) + pitchDelta),
        -90.0f, 90.0f);
}

void PlayerEntity::tick() {}
