#pragma once

#include <cstdint>
#include <functional>

namespace nbt {
class CompoundTag;
}

namespace entity::player {

/**
 * Java net.minecraft.entity.player.HungerManager: food level, saturation,
 * exhaustion and the starvation/regen timer. update() runs the Java
 * tick logic; the caller supplies world state (difficulty, gamerule,
 * health, heal/damage hooks) since the manager has no world/player
 * reference of its own.
 */
class HungerManager {
public:
    // Everything HungerManager.update needs from the player/world, like
    // Java's PlayerEntity + World arguments.
    struct UpdateHooks {
        int difficulty = 2;          // 0 peaceful, 1 easy, 2 normal, 3 hard
        bool naturalRegeneration = true; // GameRules.NATURAL_REGENERATION
        bool canFoodHeal = false;    // PlayerEntity.canFoodHeal()
        float health = 0.0f;
        std::function<void(float)> heal;   // player.heal(amount)
        // player.damage(DamageSource.STARVE, amount) — bypasses armor.
        std::function<void(float)> starveDamage;
    };

    // Java HungerManager.add: foodLevel caps at 20, saturation caps at
    // the (new) foodLevel — NOT foodLevel*2.
    void add(int food, float saturationModifier);

    // Java HungerManager.update.
    void update(const UpdateHooks& hooks);

    // Java HungerManager.fromTag/toTag (player NBT "foodLevel",
    // "foodTickTimer", "foodSaturationLevel", "foodExhaustionLevel").
    void fromTag(const nbt::CompoundTag& tag);
    void toTag(nbt::CompoundTag& tag) const;

    int getFoodLevel() const { return foodLevel_; }
    bool isNotFull() const { return foodLevel_ < 20; }
    float getSaturationLevel() const { return foodSaturationLevel_; }
    int getPrevFoodLevel() const { return prevFoodLevel_; }
    float getExhaustion() const { return exhaustion_; }
    int getFoodTickTimer() const { return foodStarvationTimer_; }

    // Java HungerManager.addExhaustion — caps at 40. The invulnerable
    // gate lives in PlayerEntity.addExhaustion; callers check it.
    void addExhaustion(float exhaustion);

    void setFoodLevel(int foodLevel) { foodLevel_ = foodLevel; }
    void setSaturationLevel(float saturationLevel) {
        foodSaturationLevel_ = saturationLevel;
    }
    // Persistence setters (WorldSaveHandler player NBT).
    void setExhaustion(float exhaustion) { exhaustion_ = exhaustion; }
    void setFoodTickTimer(int ticks) { foodStarvationTimer_ = ticks; }

private:
    int foodLevel_ = 20;
    float foodSaturationLevel_ = 5.0f;
    float exhaustion_ = 0.0f;
    int foodStarvationTimer_ = 0;
    int prevFoodLevel_ = 20;
};

} // namespace entity::player
