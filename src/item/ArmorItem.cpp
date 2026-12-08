#include "item/ArmorItem.h"
#include "inventory/PlayerInventory.h"
#include "util/Logger.h"

namespace item {

ArmorItem::ArmorItem(int id, int slot, int protection, float toughness)
    : Item(id), slot_(slot), protection_(protection), toughness_(toughness) {
}

ActionResult ArmorItem::use(ItemUsageContext& context) {
    // Java ArmorItem.use -> MobEntity.getPreferredEquipmentSlot: equip
    // into the preferred slot. Java 1.14.4 FAILs when occupied; we swap
    // instead — the worn piece returns to the hand slot, matching the
    // inventory-screen equip behavior players expect.
    if (!context.inventory || !context.stack ||
        slot_ < 0 || slot_ >= inventory::PlayerInventory::ARMOR_SIZE)
        return ActionResult::PASS;
    inventory::ItemStack& worn = context.inventory->armor[slot_];
    ::util::Logger::info("Armor", "equip id=" + std::to_string(id_) +
        " slot=" + std::to_string(slot_) +
        " stackItem=" + std::to_string(context.stack->item) +
        " count=" + std::to_string(context.stack->count) +
        " ctxSlot=" + std::to_string(context.slot) +
        " hand=" + std::to_string(context.hand) +
        " swap=" + std::to_string(worn.isEmpty() ? 0 : 1));
    inventory::ItemStack previous = worn;
    worn = *context.stack;
    *context.stack = previous;
    if (context.notifyStackChanged) context.notifyStackChanged();
    return ActionResult::SUCCESS;
}

} // namespace item
