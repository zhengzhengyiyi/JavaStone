#pragma once

#include "item/Item.h"

namespace item {

// Java: ArmorItem (net.minecraft.item.ArmorItem) — equippable armor with a
// protection value per slot and armor toughness. Slot order matches
// PlayerInventory::armor: 0=head, 1=chest, 2=legs, 3=feet.
class ArmorItem : public Item {
public:
    ArmorItem(int id, int slot, int protection, float toughness);

    int getMaxCount() const override { return 1; }
    int getArmorSlot() const override { return slot_; }
    int getArmorPoints() const override { return protection_; }
    float getArmorToughness() const override { return toughness_; }
    // Java ArmorItem.use: right-click equips into the preferred slot
    // when it's empty (FAIL when occupied).
    ActionResult use(ItemUsageContext& context) override;

private:
    int slot_ = -1;
    int protection_ = 0;
    float toughness_ = 0.0f;
};

} // namespace item
