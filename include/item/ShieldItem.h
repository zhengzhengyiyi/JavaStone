#pragma once

#include "item/Item.h"

namespace item {

// Java: ShieldItem — right-click raises the shield (UseAction.BLOCK,
// 72000-tick use); blocking negates frontal damage server-side.
class ShieldItem : public Item {
public:
    explicit ShieldItem(int id) : Item(id) {}

    ActionResult use(ItemUsageContext& /*context*/) override {
        // Java ShieldItem.use: setCurrentHand unconditionally.
        return ActionResult::SUCCESS;
    }
    int getMaxUseTime() const override { return 72000; }
    util::UseAction getUseAction() const override {
        return util::UseAction::BLOCK;
    }
};

} // namespace item
