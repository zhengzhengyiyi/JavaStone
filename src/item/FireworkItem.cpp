#include "item/FireworkItem.h"
#include "inventory/ItemStack.h"

namespace item {

namespace {
void consumeOne(inventory::ItemStack* stack) {
    if (!stack) return;
    if (stack->count > 1) --stack->count;
    else stack->count = 0;
}
} // namespace

// Java FireworkItem.useOnBlock: spawn FireworkEntity at the hit position
// and decrement. context.launchFirework is the server-side spawn hook —
// the client predicts the rising/burst visual from the interact-block
// packet; the server stays authoritative for the consume + burst damage.
ActionResult FireworkItem::useOnBlock(ItemUsageContext& context) {
    if (!context.stack || context.stack->isEmpty()) return ActionResult::PASS;
    const inventory::ItemStack rocket = *context.stack;
    if (!context.creative) consumeOne(context.stack);
    if (context.notifyStackChanged) context.notifyStackChanged();
    if (context.launchFirework) {
        context.launchFirework(false, rocket,
                               context.blockX + context.hitX,
                               context.blockY + context.hitY,
                               context.blockZ + context.hitZ);
    }
    return ActionResult::SUCCESS;
}

// Java FireworkItem.use: only while the player isFallFlying — attaches a
// FireworkEntity to the shooter which boosts velocity each tick until its
// lifeTime expires, then bursts. context.fallFlying mirrors the server's
// playerFallFlying_ flag (START_FALL_FLYING + airborne + usable elytra).
ActionResult FireworkItem::use(ItemUsageContext& context) {
    if (!context.fallFlying || !context.stack || context.stack->isEmpty())
        return ActionResult::PASS;
    const inventory::ItemStack rocket = *context.stack;
    if (!context.creative) consumeOne(context.stack);
    if (context.notifyStackChanged) context.notifyStackChanged();
    if (context.launchFirework) {
        context.launchFirework(true, rocket,
                               context.playerX, context.playerY,
                               context.playerZ);
    }
    return ActionResult::SUCCESS;
}

} // namespace item
