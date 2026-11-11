#pragma once

#include "item/Item.h"

namespace item {

// Java: EnderEyeItem / EyeOfEnderItem — right-click throws a homing
// EyeOfEnderEntity toward the nearest stronghold; right-clicking an
// unfilled End Portal Frame inserts the eye and, once all 12 frames
// are filled, activates the End portal.
class EyeOfEnderItem : public Item {
public:
    explicit EyeOfEnderItem(int id) : Item(id) {}

    ActionResult useOnBlock(ItemUsageContext& context) override;
    ActionResult use(ItemUsageContext& context) override;
};

} // namespace item
