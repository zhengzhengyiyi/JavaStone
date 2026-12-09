#include "item/BucketItem.h"
#include "block/Blocks.h"
#include "block/BlockClass.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"
#include "inventory/PlayerInventory.h"
#include "server/world/ServerWorld.h"
#include "util/math/BlockPos.h"

#include <algorithm>
#include <cmath>

namespace item {

namespace {

// Item id for a namespaced item identifier ("minecraft:bucket" etc.).
int itemIdFor(const char* identifier) {
    const inventory::ItemDefinition* def =
        inventory::ItemRegistry::byIdentifier(identifier);
    return def ? def->id : 0;
}

} // namespace

ActionResult BucketItem::use(ItemUsageContext& context) {
    if (!context.world || !context.stack || context.stack->isEmpty())
        return ActionResult::FAIL;

    // Eye position like Java's raycast origin (player pos + eye height).
    const double eyeX = context.playerX;
    const double eyeY = context.playerY + 1.62;
    const double eyeZ = context.playerZ;
    const double reach = context.creative ? 5.0 : 4.5;

    if (!fluidName_) {
        // Empty bucket: SOURCE_ONLY raycast finds still fluid blocks.
        const auto hit = context.world->raycastBlock(
            eyeX, eyeY, eyeZ, context.yaw, context.pitch, reach, true);
        if (!hit) return ActionResult::PASS;
        const std::uint16_t hitId =
            context.world->getBlock(hit->x, hit->y, hit->z);
        const std::string fluidName = block::Blocks::fromRawId(hitId).name;
        const char* filled = nullptr;
        if (fluidName == "minecraft:water") filled = "minecraft:water_bucket";
        else if (fluidName == "minecraft:lava") filled = "minecraft:lava_bucket";
        if (!filled) return ActionResult::FAIL;

        // Drain the fluid block (FluidDrainable.tryDrainFluid).
        if (!context.world->setBlock(hit->x, hit->y, hit->z, 0))
            return ActionResult::FAIL;
        if (context.notifyBlockChanged)
            context.notifyBlockChanged(hit->x, hit->y, hit->z, 0);
        return consumeOrSwap(context, filled);
    }

    // Filled bucket: NONE raycast ignores fluids entirely.
    const auto hit = context.world->raycastBlock(
        eyeX, eyeY, eyeZ, context.yaw, context.pitch, reach, false);
    if (!hit) return ActionResult::PASS;
    if (placeFluid(context, hit->x, hit->y, hit->z, hit->face, 0)) {
        return consumeOrSwap(context, "minecraft:bucket");
    }
    return ActionResult::FAIL;
}

bool BucketItem::placeFluid(ItemUsageContext& context, int x, int y, int z,
                            int face, int depth) {
    // First cell is the clicked block's neighbour; if that cannot take
    // fluid, Java's placeFluid recurses one more face-offset away.
    if (depth == 0) {
        static const int kOffsets[6][3] = {
            {0, -1, 0}, {0, 1, 0}, {0, 0, -1},
            {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}};
        x += kOffsets[face][0];
        y += kOffsets[face][1];
        z += kOffsets[face][2];
    } else if (depth > 1) {
        return false;
    }

    const std::uint16_t existing = context.world->getBlock(x, y, z);
    bool placeable = existing == 0;
    if (!placeable) {
        const block::BlockDefinition& def =
            block::Blocks::fromRawId(existing);
        // Java: isAir || !material.isSolid() || isReplaceable ||
        // FluidFillable.canFillWithFluid.
        placeable = def.fluid || !def.solid ||
                    block::fluidCanEnter(def.name);
    }
    if (!placeable) {
        if (depth == 0) return placeFluid(context, x, y, z, face, 1);
        return false;
    }

    // Java BucketItem.placeFluid: world.dimension.doesWaterVaporize() &&
    // fluid == WATER — in the Nether (ultrawarm) water evaporates: the use
    // succeeds, the bucket empties, and no block is placed. Lava is
    // unaffected; the End is not ultrawarm so water works there.
    if (context.world->dimension() == ::world::Dimension::Nether &&
        *fluidName_ == "minecraft:water") {
        return true;
    }

    const std::uint16_t fluidId = static_cast<std::uint16_t>(
        block::Blocks::getId(*fluidName_));
    if (!context.world->setBlock(x, y, z, fluidId)) return false;
    if (context.notifyBlockChanged)
        context.notifyBlockChanged(x, y, z, fluidId);
    return true;
}

ActionResult BucketItem::consumeOrSwap(ItemUsageContext& context,
                                       const char* swapToIdentifier) {
    if (context.creative) return ActionResult::SUCCESS;

    const int swapId = itemIdFor(swapToIdentifier);
    if (swapId == 0) return ActionResult::FAIL;
    // Filling (water/lava bucket out) fires the filled_bucket trigger;
    // emptying back to "minecraft:bucket" does not.
    if (std::string(swapToIdentifier) != "minecraft:bucket")
        context.filledBucketItemId = swapId;

    // getFilledStack: decrement the held stack; the swapped bucket goes
    // into the inventory (merge or empty slot), or stays in hand when
    // the held stack was a single item.
    if (context.stack->count > 1) {
        --context.stack->count;
        const inventory::ItemDefinition* swapDef =
            inventory::ItemRegistry::byId(swapId);
        const int maxCount = swapDef ? swapDef->maxCount : 64;
        bool placed = false;
        if (context.inventory) {
            // Merge into existing stacks of the same item first.
            for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE; ++i) {
                inventory::ItemStack other =
                    context.inventory->getSlotByIndex(i);
                if (other.item == swapId && other.count < maxCount) {
                    other.count = std::min(maxCount, other.count + 1);
                    context.inventory->setSlotByIndex(i, other);
                    placed = true;
                    break;
                }
            }
            if (!placed) {
                for (int i = 0; i < inventory::PlayerInventory::MAIN_SIZE; ++i) {
                    if (context.inventory->getSlotByIndex(i).isEmpty()) {
                        context.inventory->setSlotByIndex(
                            i, inventory::ItemStack(swapId, 1));
                        placed = true;
                        break;
                    }
                }
            }
        }
        if (!placed) return ActionResult::FAIL;
    } else {
        context.stack->item = swapId;
        context.stack->count = 1;
        context.stack->damage = 0;
    }
    if (context.notifyStackChanged) context.notifyStackChanged();
    return ActionResult::SUCCESS;
}

} // namespace item
