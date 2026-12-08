#include "item/ElytraItem.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"

namespace item {

bool ElytraItem::isUsable(const inventory::ItemStack& stack) {
    const int maxDamage = inventory::itemMaxDamage(stack.item);
    return maxDamage > 0 && stack.damage < maxDamage - 1;
}

} // namespace item
