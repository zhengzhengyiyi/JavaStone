#pragma once

#include "item/Item.h"

namespace item {

// Java TridentItem: charging is a SPEAR use action; releasing launches
// the trident while riptide/loyalty-specific behavior remains deferred.
class TridentItem : public Item {
public:
    explicit TridentItem(int id) : Item(id) {}

    util::UseAction getUseAction() const override {
        return util::UseAction::SPEAR;
    }

    int getMaxUseTime() const override { return 72000; }

    ActionResult use(ItemUsageContext& context) override;
};

} // namespace item
