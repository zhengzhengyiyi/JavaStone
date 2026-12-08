#pragma once

#include "item/Item.h"

namespace item {

// Java: FireworkItem (net.minecraft.item.FireworkItem) — use() launches a
// rocket attached to the player while fall flying (elytra boost); useOnBlock
// lobs a rocket that rises and bursts after its Flight-based lifetime.
class FireworkItem final : public Item {
public:
    explicit FireworkItem(int id) : Item(id) {}

    int getMaxCount() const override { return 64; }

    ActionResult useOnBlock(ItemUsageContext& context) override;
    ActionResult use(ItemUsageContext& context) override;
};

} // namespace item
