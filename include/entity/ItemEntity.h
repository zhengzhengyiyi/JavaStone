#pragma once

#include "entity/Entity.h"
#include "inventory/ItemStack.h"
#include "util/math/Box.h"

#include <array>
#include <functional>
#include <optional>
#include <string>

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

    // Java ItemEntity.health (default 5): damage sources like explosions
    // subtract from it; <=0 destroys the entity (nether_star is exempt
    // from explosive damage like Java's Item.damage check).
    int getHealth() const { return health_; }
    void setHealth(int health) { health_ = health; }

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

    // Thrown ender pearl (Java ThrownEnderpearlEntity extends
    // ThrownItemEntity): signalThrownPearl stores the launch velocity;
    // each server tick tickThrownPearl steps the projectile (0.03
    // gravity, 0.99 drag) and reports block impact so the server can
    // teleport the owner like Java's onCollision.
    void signalThrownPearl(double vx, double vy, double vz);
    bool isThrownPearl() const { return thrownPearl_; }
    // Returns true when the pearl's next position intersects a block.
    bool tickThrownPearl(
        const std::function<bool(const Math::Box&)>& collides);

    // Thrown potion (Java ThrownPotionEntity extends ThrowableItemEntity):
    // same projectile flight as the pearl; on impact the server applies
    // the potion's effects in an area (splash) or to entities in range.
    // `potionType` is the stack's "Potion" NBT string; lingering potions
    // flag the cloud variant (applied once here — no persistent cloud).
    void signalThrownPotion(double vx, double vy, double vz,
                            const std::string& potionType, bool lingering,
                            const std::vector<inventory::ItemStack::CustomPotionEffect>&
                                customEffects = {});
    bool isThrownPotion() const { return thrownPotion_; }
    const std::string& getPotionType() const { return potionType_; }
    const std::vector<inventory::ItemStack::CustomPotionEffect>&
        getPotionCustomEffects() const { return customPotionEffects_; }
    bool isLingeringPotion() const { return lingeringPotion_; }
    // Thrown item (Java ThrownItemEntity subclasses: SnowballEntity,
    // ThrownEggEntity, ThrownExperienceBottleEntity): same projectile
    // flight; `kind` selects the impact behaviour — "snowball",
    // "egg" or "experience_bottle".
    void signalThrownItem(double vx, double vy, double vz,
                          const std::string& kind);
    bool isThrownItem() const { return thrownItem_; }
    const std::string& getThrownItemKind() const { return thrownItemKind_; }
    bool isThrownProjectile() const {
        return thrownPearl_ || thrownPotion_ || thrownItem_;
    }

    // Java ItemEntity: 5 HP, damaged by fire/lava; water applies
    // buoyancy + heavy drag instead of normal gravity.
    void hurt(float amount) { health_ -= amount; }
    bool isDead() const { return health_ <= 0; }
    void setInWater(bool inWater) { inWater_ = inWater; }

    // Server broadcast bookkeeping: remembers the position last sent in
    // an EntityPositionS2CPacket so settled items stop emitting a packet
    // every tick (Java's tracker only sends move packets on delta).
    // Returns true when the caller should send a position update.
    bool consumeNetPositionUpdate() {
        const double dx = getX() - netX_;
        const double dy = getY() - netY_;
        const double dz = getZ() - netZ_;
        const bool moved = dx * dx + dy * dy + dz * dz > 1e-6;
        // Still resend every 20 ticks so onGround stays fresh.
        if (netSent_ && !moved && (age_ % 20) != 0) return false;
        netX_ = getX(); netY_ = getY(); netZ_ = getZ();
        netSent_ = true;
        return true;
    }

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
    int health_ = 5;
    double velocityX_ = 0.0;
    double velocityY_ = 0.0;
    double velocityZ_ = 0.0;
    bool onGround_ = false;
    std::optional<std::array<double, 3>> eyeTarget_;
    int eyeLife_ = 0;
    bool eyeDropsItem_ = false;
    bool thrownPearl_ = false;
    bool thrownPotion_ = false;
    bool thrownItem_ = false;
    std::string thrownItemKind_;
    bool lingeringPotion_ = false;
    bool inWater_ = false;
    std::string potionType_;
    std::vector<inventory::ItemStack::CustomPotionEffect> customPotionEffects_;
    // Last position broadcast to clients (see consumeNetPositionUpdate).
    double netX_ = 0.0;
    double netY_ = 0.0;
    double netZ_ = 0.0;
    bool netSent_ = false;
};

} // namespace entity
