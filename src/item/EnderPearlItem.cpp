#include "item/EnderPearlItem.h"

#include "inventory/ItemStack.h"

namespace item {

ActionResult EnderPearlItem::use(ItemUsageContext& context) {
    // Java EnderPearlItem.use: decrements the stack (non-creative),
    // plays the throw sound and spawns ThrownEnderpearlEntity. The
    // server callback owns the spawn; consume on success like
    // EyeOfEnderItem.
    if (context.throwEnderPearl && context.throwEnderPearl() &&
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
