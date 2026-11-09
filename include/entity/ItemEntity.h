#pragma once

#include "entity/Entity.h"
#include "util/math/Box.h"

#include <functional>

namespace entity {

/**
 * ItemEntity mirrors Java's net.minecraft.entity.ItemEntity: a non-living
 * entity carrying an item stack that falls with gravity, rests on the
 * ground, and is picked up by players. Registered as "minecraft:item" in
 * EntityTypes.
 */
class ItemEntity final : public Entity {
public:
    ItemEntity(std::int32_t id, int itemId, int count, double x, double y, double z);

    int getItemId() const { return itemId_; }
    int getCount() const { return count_; }
    void setCount(int count) { count_ = count; }
    // Java ItemEntity.getStack()/setStack() equivalent: the carried stack is
    // identified by registry item id + count (no NBT data yet).
    int getItemAge() const { return age_; }
    void setItemAge(int age) { age_ = age; }

    double getVelocityX() const { return velocityX_; }
    double getVelocityY() const { return velocityY_; }
    double getVelocityZ() const { return velocityZ_; }
    void setVelocity(double x, double y, double z) {
        velocityX_ = x;
        velocityY_ = y;
        velocityZ_ = z;
    }
    bool isOnGround() const { return onGround_; }

    bool isLiving() const override { return false; }
    void tick() override {}

    // Java ItemEntity.tick movement: gravity, drag, axis-separated collision.
    // `collides` queries the world for the entity's 0.25x0.25 box.
    void tickWithCollision(const std::function<bool(const Math::Box&)>& collides);

private:
    int itemId_ = 0;
    int count_ = 0;
    int age_ = 0;
    double velocityX_ = 0.0;
    double velocityY_ = 0.0;
    double velocityZ_ = 0.0;
    bool onGround_ = false;
};

} // namespace entity
