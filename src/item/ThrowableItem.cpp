#include "item/ThrowableItem.h"

#include "inventory/ItemStack.h"

namespace item {

ActionResult ThrowableItem::use(ItemUsageContext& context) {
    // Java SnowballItem/EggItem/ExperienceBottleItem.use: decrements
    // the stack (non-creative) and spawns the thrown entity. The
    // server callback owns the spawn; consume on success like
    // EnderPearlItem.
    if (context.throwItemEntity && context.throwItemEntity(kind_) &&
        !context.creative && context.stack) {
        if (context.stack->count > 1) {
            --context.stack->count;
        } else {
            context.stack->count = 0;
        }
        if (context.notifyStackChanged) context.notifyStackChanged();
    }
    return ActionResult::SUCCESS;
}

} // namespace item
