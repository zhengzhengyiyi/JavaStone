#pragma once

#include "item/Item.h"

namespace item {

// Java: BowItem / RangedWeaponItem — right-click draws the bow
// (72000-tick use action); releasing fires an arrow with pull progress.
class BowItem : public Item {
public:
    explicit BowItem(int id) : Item(id) {}

    ActionResult use(ItemUsageContext& context) override;
    int getMaxUseTime() const override { return 72000; }
    util::UseAction getUseAction() const override {
        return util::UseAction::BOW;
    }
};

} // namespace item
