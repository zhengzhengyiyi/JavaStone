#pragma once

#include "item/Item.h"

namespace item {

// Java PotionItem/SplashPotionItem/LingeringPotionItem: all three are
// drinkable (use action DRINK, 32-tick use). finishUsing consumes one
// and — for the plain drinkable potion only — leaves a glass bottle.
// The actual status effects are applied server-side through the
// ItemUsageContext::applyPotionType callback (it owns playerEffects_).
class PotionItem : public Item {
public:
    PotionItem(int id) : Item(id) {}

    util::UseAction getUseAction() const override {
        return util::UseAction::DRINK;
    }
    // Drinkable potions: 32-tick drink. Splash/lingering are thrown
    // projectiles in Java (no use timer) — resolved per item id.
    int getMaxUseTime() const override;
    // Potions are always drinkable (Java PotionItem.use has no food
    // check — it just returns consume). Splash/lingering throw a
    // ThrownPotionEntity instead.
    ActionResult use(ItemUsageContext& context) override;
    void finishUsing(ItemUsageContext& context) override;
};

} // namespace item
