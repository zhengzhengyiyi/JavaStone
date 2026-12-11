#pragma once

#include "item/Item.h"

#include <string>

namespace item {

// Java: SnowballItem / EggItem / ExperienceBottleItem — right-click
// throws a ThrownItemEntity projectile (snowball, egg, XP bottle).
// Impact behaviour lives server-side in tickDroppedItems.
class ThrowableItem : public Item {
public:
    ThrowableItem(int id, std::string kind)
        : Item(id), kind_(std::move(kind)) {}

    ActionResult use(ItemUsageContext& context) override;

private:
    std::string kind_;
};

} // namespace item
