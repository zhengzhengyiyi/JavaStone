#include "item/BoatItem.h"

#include "inventory/ItemStack.h"
#include "server/world/ServerWorld.h"

namespace item {

ActionResult BoatItem::use(ItemUsageContext& context) {
    if (!context.world || !context.stack || context.stack->isEmpty() ||
        !context.spawnBoat) {
        return ActionResult::FAIL;
    }

    // Java BoatItem.use: FluidHandling.ANY raycast from the eyes; a miss
    // passes so other hands/logic can try.
    const double eyeX = context.playerX;
    const double eyeY = context.playerY + 1.62;
    const double eyeZ = context.playerZ;
    const double reach = context.creative ? 5.0 : 4.5;
    const auto hit = context.world->raycastBlock(
        eyeX, eyeY, eyeZ, context.yaw, context.pitch, reach, true);
    if (!hit) return ActionResult::PASS;

    // Java: the boat spawns at the raycast hit position with the player's
    // yaw. RaycastHit carries block+face, so the spawn point is the block
    // centre pushed half a cell along the face normal — the hit plane.
    static const double kFaceOffset[6][3] = {
        {0, -0.5, 0}, {0, 0.5, 0}, {0, 0, -0.5},
        {0, 0, 0.5}, {-0.5, 0, 0}, {0.5, 0, 0}};
    const double sx = hit->x + 0.5 + kFaceOffset[hit->face][0];
    const double sy = hit->y + 0.5 + kFaceOffset[hit->face][1];
    const double sz = hit->z + 0.5 + kFaceOffset[hit->face][2];
    // The server callback owns collision checks, entity creation and the
    // spawn packet.
    if (!context.spawnBoat(boatType_, sx, sy, sz, context.yaw)) {
        return ActionResult::FAIL;
    }
    if (!context.creative && context.stack->count > 0) {
        --context.stack->count;
        if (context.stack->count <= 0) context.stack->item = 0;
        if (context.notifyStackChanged) context.notifyStackChanged();
    }
    return ActionResult::SUCCESS;
}

} // namespace item
