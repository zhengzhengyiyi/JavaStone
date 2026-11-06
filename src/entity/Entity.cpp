#include "entity/Entity.h"

#include <algorithm>
#include <cmath>

Entity::Entity(std::int32_t id) : id_(id) {}

std::int32_t Entity::getId() const { return id_; }
double Entity::getX() const { return x_; }
double Entity::getY() const { return y_; }
double Entity::getZ() const { return z_; }
int Entity::getBlockX() const { return static_cast<int>(std::floor(x_)); }
int Entity::getBlockY() const { return static_cast<int>(std::floor(y_)); }
int Entity::getBlockZ() const { return static_cast<int>(std::floor(z_)); }
float Entity::getYaw() const { return yaw_; }
float Entity::getPitch() const { return pitch_; }

void Entity::setPosition(double x, double y, double z) {
    x_ = x;
    y_ = y;
    z_ = z;
}

void Entity::setPosition(double x, double y, double z, float yaw, float pitch) {
    setPosition(x, y, z);
    setRotation(yaw, pitch);
}

void Entity::setRotation(float yaw, float pitch) {
    yaw_ = std::fmod(yaw + 180.0f, 360.0f);
    if (yaw_ < 0.0f) yaw_ += 360.0f;
    yaw_ -= 180.0f;
    pitch_ = std::clamp(pitch, -90.0f, 90.0f);
}

bool Entity::isLiving() const { return false; }