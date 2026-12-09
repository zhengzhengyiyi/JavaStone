#include "item/EndCrystalItem.h"

#include "block/Blocks.h"
#include "inventory/ItemStack.h"
#include "server/world/ServerWorld.h"

namespace item {

ActionResult EndCrystalItem::useOnBlock(ItemUsageContext& context) {
    // Java EndCrystalItem.useOnBlock: the clicked block must be obsidian
    // or bedrock, the block above must be air, and the server callback
    // owns the entity-box check + spawn + respawnDragon trigger.
    if (!context.world || !context.stack) return ActionResult::FAIL;
    const std::uint16_t clicked = context.world->getBlock(
        context.blockX, context.blockY, context.blockZ);
    const std::uint16_t obsidian = static_cast<std::uint16_t>(
        block::BlockId::OBSIDIAN);
    const std::uint16_t bedrock = static_cast<std::uint16_t>(
        block::BlockId::BEDROCK);
    if (clicked != obsidian && clicked != bedrock) return ActionResult::FAIL;
    if (context.world->getBlock(
            context.blockX, context.blockY + 1, context.blockZ) !=
        static_cast<std::uint16_t>(block::BlockId::AIR))
        return ActionResult::FAIL;
    if (!context.spawnEndCrystal ||
        !context.spawnEndCrystal(context.blockX, context.blockY,
                                 context.blockZ))
        return ActionResult::FAIL;
    // Java: context.getStack().decrement(1) — unconditional, but the
    // engine's convention skips creative like every other item.
    if (!context.creative) {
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
