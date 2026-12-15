#include "entity/player/HungerManager.h"

#include <algorithm>

#include "nbt/CompoundTag.h"

namespace entity::player {

void HungerManager::add(int food, float saturationModifier) {
    foodLevel_ = std::min(food + foodLevel_, 20);
    foodSaturationLevel_ = std::min(
        foodSaturationLevel_ + static_cast<float>(food) * saturationModifier * 2.0f,
        static_cast<float>(foodLevel_));
}

void HungerManager::update(const UpdateHooks& hooks) {
    prevFoodLevel_ = foodLevel_;
    if (exhaustion_ > 4.0f) {
        exhaustion_ -= 4.0f;
        if (foodSaturationLevel_ > 0.0f) {
            foodSaturationLevel_ =
                std::max(foodSaturationLevel_ - 1.0f, 0.0f);
        } else if (hooks.difficulty != 0) {
            foodLevel_ = std::max(foodLevel_ - 1, 0);
        }
    }
    const bool naturalRegen = hooks.naturalRegeneration;
    if (naturalRegen && foodSaturationLevel_ > 0.0f && hooks.canFoodHeal &&
        foodLevel_ >= 20) {
        if (++foodStarvationTimer_ >= 10) {
            const float f = std::min(foodSaturationLevel_, 6.0f);
            if (hooks.heal) hooks.heal(f / 6.0f);
            addExhaustion(f);
            foodStarvationTimer_ = 0;
        }
    } else if (naturalRegen && foodLevel_ >= 18 && hooks.canFoodHeal) {
        if (++foodStarvationTimer_ >= 80) {
            if (hooks.heal) hooks.heal(1.0f);
            addExhaustion(6.0f);
            foodStarvationTimer_ = 0;
        }
    } else if (foodLevel_ <= 0) {
        if (++foodStarvationTimer_ >= 80) {
            if (hooks.health > 10.0f || hooks.difficulty == 3 ||
                (hooks.health > 1.0f && hooks.difficulty == 2)) {
                if (hooks.starveDamage) hooks.starveDamage(1.0f);
            }
            foodStarvationTimer_ = 0;
        }
    } else {
        foodStarvationTimer_ = 0;
    }
}

void HungerManager::fromTag(const nbt::CompoundTag& tag) {
    // Java: tag.contains("foodLevel", 99) — any numeric tag.
    if (!tag.contains("foodLevel", 99)) return;
    foodLevel_ = tag.getInt("foodLevel");
    foodStarvationTimer_ = tag.getInt("foodTickTimer");
    foodSaturationLevel_ = tag.getFloat("foodSaturationLevel");
    exhaustion_ = tag.getFloat("foodExhaustionLevel");
}

void HungerManager::toTag(nbt::CompoundTag& tag) const {
    tag.putInt("foodLevel", foodLevel_);
    tag.putInt("foodTickTimer", foodStarvationTimer_);
    tag.putFloat("foodSaturationLevel", foodSaturationLevel_);
    tag.putFloat("foodExhaustionLevel", exhaustion_);
}

void HungerManager::addExhaustion(float exhaustion) {
    exhaustion_ = std::min(exhaustion_ + exhaustion, 40.0f);
}

} // namespace entity::player
