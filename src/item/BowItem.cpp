#include "item/BowItem.h"

#include "enchantment/Enchantment.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"
#include "inventory/PlayerInventory.h"

namespace item {

namespace {

// Java PlayerEntity.getArrowType / BOW_PROJECTILES: arrow, spectral
// arrow and tipped arrow all count as bow ammunition.
bool isBowProjectile(int itemId) {
    const auto* def = inventory::ItemRegistry::byId(itemId);
    if (!def) return false;
    return def->identifier == "minecraft:arrow" ||
           def->identifier == "minecraft:spectral_arrow" ||
           def->identifier == "minecraft:tipped_arrow";
}

} // namespace

ActionResult BowItem::use(ItemUsageContext& context) {
    // Java BowItem.use: creative, infinity-enchanted, or a matching
    // arrow in the inventory starts the draw; otherwise it fails.
    bool infinite = false;
    if (context.stack) {
        infinite = enchantment::effectiveLevel(
            *context.stack, enchantment::INFINITY_ENCHANT) > 0;
    }
    if (context.creative || infinite) return ActionResult::SUCCESS;
    if (!context.inventory) return ActionResult::FAIL;
    for (const auto& s : context.inventory->main)
        if (!s.isEmpty() && isBowProjectile(s.item))
            return ActionResult::SUCCESS;
    for (const auto& s : context.inventory->offHand)
        if (!s.isEmpty() && isBowProjectile(s.item))
            return ActionResult::SUCCESS;
    return ActionResult::FAIL;
}

} // namespace item
