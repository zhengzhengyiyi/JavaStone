#pragma once

#include <cstdint>

class Entity {
public:
    explicit Entity(std::int32_t id = 0);
    virtual ~Entity() = default;

    std::int32_t getId() const;
    void setId(std::int32_t id) { id_ = id; }
    double getX() const;
    double getY() const;
    double getZ() const;
    int getBlockX() const;
    int getBlockY() const;
    int getBlockZ() const;
    float getYaw() const;
    float getPitch() const;
    void setPosition(double x, double y, double z);
    void setPosition(double x, double y, double z, float yaw, float pitch);
    void setRotation(float yaw, float pitch);
    virtual bool isLiving() const;
    virtual void tick() = 0;

protected:
    std::int32_t id_;
    double x_ = 0.0;
    double y_ = 0.0;
    double z_ = 0.0;
    float yaw_ = 0.0f;
    float pitch_ = 0.0f;
};
