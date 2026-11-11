#pragma once

#include "entity/Entity.h"
#include "util/math/Box.h"

#include <array>
#include <functional>
#include <optional>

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
    // Java ItemEntity.pickupDelay: ticks before the item can be picked up
    // (decremented inside tickWithCollision). INT_MAX = never (creative).
    int getPickupDelay() const { return pickupDelay_; }
    void setPickupDelay(int delay) { pickupDelay_ = delay; }
    bool canPickup() const { return pickupDelay_ == 0; }

    double getVelocityX() const { return velocityX_; }
    double getVelocityY() const { return velocityY_; }
    double getVelocityZ() const { return velocityZ_; }
    void setVelocity(double x, double y, double z) {
        velocityX_ = x;
        velocityY_ = y;
        velocityZ_ = z;
    }
    bool isOnGround() const { return onGround_; }

    // Eye of Ender homing (Java EyeOfEnderEntity): signalToEnderEye sets
    // the target the entity steers toward each tick; tickEnderEye advances
    // the flight and reports Flying / DropItem (4/5 chance) / Shatter
    // (1/5) after the 80-tick lifetime.
    void signalToEnderEye(double tx, double ty, double tz);
    bool isEnderEye() const { return eyeTarget_.has_value(); }
    enum class EyeTickResult { Flying, DropItem, Shatter };
    EyeTickResult tickEnderEye();
    // Java: on expiry the eye becomes a normal dropped item (or breaks).
    void convertEyeToItem();

    bool isLiving() const override { return false; }
    void tick() override {}

    // Java ItemEntity.tick movement: pickup-delay countdown, gravity,
    // conditional move (skipped while settled), slipperiness drag and
    // ground bounce. `collides` queries the world for the entity's
    // 0.25x0.25 box; `getSlipperiness` returns the block below's
    // slipperiness (Java uses it for ground friction).
    void tickWithCollision(
        const std::function<bool(const Math::Box&)>& collides,
        const std::function<float(const Math::Box&)>& getSlipperiness = {});

private:
    int itemId_ = 0;
    int count_ = 0;
    int age_ = 0;
    int pickupDelay_ = 0;
    double velocityX_ = 0.0;
    double velocityY_ = 0.0;
    double velocityZ_ = 0.0;
    bool onGround_ = false;
    std::optional<std::array<double, 3>> eyeTarget_;
    int eyeLife_ = 0;
    bool eyeDropsItem_ = false;
};

} // namespace entity
