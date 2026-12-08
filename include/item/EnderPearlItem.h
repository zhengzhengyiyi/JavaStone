#pragma once

#include "item/Item.h"

namespace item {

// Java: EnderPearlItem / ThrownEnderpearlEntity — right-click throws a
// pearl projectile; on impact the thrower teleports to it and takes 5
// fall damage (server side, like Java's onCollision).
class EnderPearlItem : public Item {
public:
    explicit EnderPearlItem(int id) : Item(id) {}

    ActionResult use(ItemUsageContext& context) override;
    // Java Item.getItemCooldownManager().set(this, 20) in use().
    int getUseCooldownTicks() const override { return 20; }
};

} // namespace item
