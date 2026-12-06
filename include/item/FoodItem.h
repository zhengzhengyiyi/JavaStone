#pragma once

#include "item/Item.h"
#include "effect/StatusEffect.h"

#include <optional>
#include <string>
#include <vector>

namespace item {

// Java FoodComponent.statusEffect — an effect granted when the food is
// finished (golden apple -> Absorption + Regeneration).
struct FoodEffect {
    effect::Id id = effect::Id::SPEED;
    int amplifier = 0;
    int durationTicks = 0;
};

// Java: FoodItem / the food() item setting — edible items with a
// FoodComponent (hunger + saturation).
class FoodItem : public Item {
public:
    FoodItem(int id, FoodComponent food) : Item(id) {
        setFoodComponent(std::move(food));
    }

    util::UseAction getUseAction() const override {
        return util::UseAction::EAT;
    }
    int getMaxUseTime() const override { return 32; } // ~1.6s like Java
    // Java ChorusFruitItem.use: getItemCooldownManager().set(this, 20).
    int getUseCooldownTicks() const override;
};

// Port of net.minecraft.item.FoodComponents — the vanilla food table.
// Returns nullopt for non-food items.
std::optional<FoodComponent> foodComponentFor(const std::string& identifier);

// Status effects granted on finishUsing (empty for most foods).
const std::vector<FoodEffect>& foodEffectsFor(const std::string& identifier);

} // namespace item
