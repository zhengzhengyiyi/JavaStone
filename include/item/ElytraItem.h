#pragma once

#include "item/ArmorItem.h"

namespace item {

// Java: ElytraItem (net.minecraft.item.ElytraItem) — chest-slot equipment
// that enables fall flying. Unlike ArmorItem it grants no protection; our
// ArmorItem base with protection 0 reproduces Java's equip-into-chest
// behaviour (ElytraItem.use -> getPreferredEquipmentSlot = CHEST).
class ElytraItem final : public ArmorItem {
public:
    explicit ElytraItem(int id) : ArmorItem(id, 1, 0, 0.0f) {}

    // Java ElytraItem.isUsable: damage < maxDamage - 1.
    static bool isUsable(const inventory::ItemStack& stack);
};

} // namespace item
