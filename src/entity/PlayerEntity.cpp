#include "entity/PlayerEntity.h"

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
    const double scaledSensitivity = sensitivity * 0.6 + 0.2;
    const float turnScale = static_cast<float>(scaledSensitivity * scaledSensitivity * scaledSensitivity * 8.0 * 0.15);
    const float yaw = yaw_ + static_cast<float>(mouseDeltaX) * turnScale;
    const float pitchDelta = static_cast<float>(mouseDeltaY) * turnScale * (invertY ? -1.0f : 1.0f);
    setRotation(yaw, pitch_ + pitchDelta);
}

void PlayerEntity::tick() {}
