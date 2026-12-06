#include "item/ArmorItem.h"
#include "inventory/PlayerInventory.h"
#include "util/Logger.h"

namespace item {

ArmorItem::ArmorItem(int id, int slot, int protection, float toughness)
    : Item(id), slot_(slot), protection_(protection), toughness_(toughness) {
}

ActionResult ArmorItem::use(ItemUsageContext& context) {
    // Java ArmorItem.use -> MobEntity.getPreferredEquipmentSlot: equip
    // into the preferred slot only when it's empty.
    if (!context.inventory || !context.stack ||
        slot_ < 0 || slot_ >= inventory::PlayerInventory::ARMOR_SIZE)
        return ActionResult::PASS;
    inventory::ItemStack& worn = context.inventory->armor[slot_];
    if (!worn.isEmpty()) return ActionResult::FAIL;
    ::util::Logger::info("Armor", "equip id=" + std::to_string(id_) +
        " slot=" + std::to_string(slot_) +
        " stackItem=" + std::to_string(context.stack->item) +
        " count=" + std::to_string(context.stack->count) +
        " ctxSlot=" + std::to_string(context.slot) +
        " hand=" + std::to_string(context.hand));
    worn = *context.stack;
    *context.stack = inventory::ItemStack();
    if (context.notifyStackChanged) context.notifyStackChanged();
    return ActionResult::SUCCESS;
}

} // namespace item
