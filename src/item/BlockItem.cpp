#include "item/BlockItem.h"
#include "block/Blocks.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"
#include "server/world/ServerWorld.h"
#include "util/math/BlockPos.h"
#include "util/math/Box.h"

namespace item {

ActionResult BlockItem::useOnBlock(ItemUsageContext& context) {
    if (!context.world || !context.stack) return ActionResult::FAIL;
    const inventory::ItemDefinition* def =
        inventory::ItemRegistry::byId(context.stack->item);
    if (!def || !def->block || !block::Blocks::contains(*def->block))
        return ActionResult::FAIL;

    const Math::BlockPos placePos = Math::BlockPos(
        context.blockX, context.blockY, context.blockZ)
        .offset(static_cast<Math::Direction>(context.face));
    const std::uint16_t existing = context.world->getBlock(
        placePos.getX(), placePos.getY(), placePos.getZ());
    // Java canReplace(): air (incl. cave_air/void_air) and fluids are
    // replaceable — placement overwrites them.
    if (!block::Blocks::isPlacementReplaceable(existing))
        return ActionResult::FAIL;

    // Java BlockItem.place -> level.isUnobstructed(state, pos,
    // CollisionContext.of(player)): the placement cell may not intersect
    // the player's bounding box.
    const Math::Box playerBox(context.playerX - 0.3, context.playerY,
                              context.playerZ - 0.3,
                              context.playerX + 0.3, context.playerY + 1.8,
                              context.playerZ + 0.3);
    if (playerBox.intersects(placePos.getX(), placePos.getY(), placePos.getZ(),
                             placePos.getX() + 1.0, placePos.getY() + 1.0,
                             placePos.getZ() + 1.0))
        return ActionResult::FAIL;

    const std::uint16_t blockId =
        static_cast<std::uint16_t>(block::Blocks::getId(*def->block));
    if (!context.world->setBlock(placePos.getX(), placePos.getY(),
                                 placePos.getZ(), blockId))
        return ActionResult::FAIL;
    if (context.notifyBlockChanged)
        context.notifyBlockChanged(placePos.getX(), placePos.getY(),
                                   placePos.getZ(), blockId);

    // Creative mode does not consume blocks, like Java.
    if (!context.creative) {
        if (context.stack->count > 1) {
            --context.stack->count;
        } else {
            *context.stack = inventory::ItemStack();
        }
        if (context.notifyStackChanged) context.notifyStackChanged();
    }
    return ActionResult::SUCCESS;
}

} // namespace item
