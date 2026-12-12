#include "item/BlockItem.h"
#include "block/Blocks.h"
#include "inventory/ItemRegistry.h"
#include "inventory/ItemStack.h"
#include "server/world/ServerWorld.h"
#include "util/math/BlockPos.h"
#include "util/math/Box.h"

#include <cmath>

namespace item {

namespace {

bool isBedBlockName(const std::string& name) {
    return name.size() > 4 && name.compare(name.size() - 4, 4, "_bed") == 0;
}

// Java Entity.getHorizontalFacing -> Direction.fromRotation(yaw):
// yaw sectors are south, west, north, east.
std::string bedFacingForYaw(float yaw) {
    const int index = static_cast<int>(std::floor(yaw / 90.0f + 0.5f)) & 3;
    static const char* const kDirections[] = {"south", "west", "north", "east"};
    return kDirections[index];
}

void bedFacingOffset(const std::string& facing, int& dx, int& dz) {
    if (facing == "north") { dx = 0; dz = -1; }
    else if (facing == "south") { dx = 0; dz = 1; }
    else if (facing == "west") { dx = -1; dz = 0; }
    else { dx = 1; dz = 0; }
}

} // namespace

ActionResult BlockItem::useOnBlock(ItemUsageContext& context) {
    if (!context.world || !context.stack) return ActionResult::FAIL;
    const inventory::ItemDefinition* def =
        inventory::ItemRegistry::byId(context.stack->item);
    if (!def || !def->block || !block::Blocks::contains(*def->block))
        return ActionResult::FAIL;

    Math::BlockPos placePos = Math::BlockPos(
        context.blockX, context.blockY, context.blockZ)
        .offset(static_cast<Math::Direction>(context.face));
    // Java ItemPlacementContext: clicking a replaceable block (grass,
    // flowers, fluids, ...) places into that cell instead of the neighbor.
    if (def->block && isBedBlockName(*def->block) &&
        block::Blocks::isPlacementReplaceable(context.world->getBlock(
            context.blockX, context.blockY, context.blockZ))) {
        placePos = Math::BlockPos(context.blockX, context.blockY,
                                  context.blockZ);
    }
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

    if (def->block && isBedBlockName(*def->block)) {
        // Java BedBlockItem -> BedBlock.getPlacementState: the bed always
        // occupies two cells along the player's horizontal facing, with the
        // clicked/offset cell as foot and the facing neighbor as head.
        const std::string facing = bedFacingForYaw(context.yaw);
        int headDX = 0, headDZ = 0;
        bedFacingOffset(facing, headDX, headDZ);
        const Math::BlockPos headPos(placePos.getX() + headDX,
                                     placePos.getY(),
                                     placePos.getZ() + headDZ);
        if (headPos.getY() < 0 || headPos.getY() >= 256 ||
            !block::Blocks::isPlacementReplaceable(context.world->getBlock(
                headPos.getX(), headPos.getY(), headPos.getZ()))) {
            return ActionResult::FAIL;
        }
        // The head cell must also leave the player room — a bed whose second
        // half sits inside the player (e.g. the cell of a 1x1 hole the
        // player is standing in) must not be placed.
        if (playerBox.intersects(headPos.getX(), headPos.getY(),
                                 headPos.getZ(), headPos.getX() + 1.0,
                                 headPos.getY() + 1.0,
                                 headPos.getZ() + 1.0)) {
            return ActionResult::FAIL;
        }

        const std::string bedName = *def->block;
        const auto bedState = [&](const char* part) {
            return block::Blocks::stateId(bedName, {
                {"facing", facing},
                {"occupied", "false"},
                {"part", part},
            });
        };
        const std::uint16_t footId = static_cast<std::uint16_t>(bedState("foot"));
        const std::uint16_t headId = static_cast<std::uint16_t>(bedState("head"));
        if (!context.world->setBlock(placePos.getX(), placePos.getY(),
                                     placePos.getZ(), footId)) {
            return ActionResult::FAIL;
        }
        if (!context.world->setBlock(headPos.getX(), headPos.getY(),
                                     headPos.getZ(), headId)) {
            context.world->setBlock(placePos.getX(), placePos.getY(),
                                    placePos.getZ(), 0);
            return ActionResult::FAIL;
        }
        if (context.notifyBlockChanged) {
            context.notifyBlockChanged(placePos.getX(), placePos.getY(),
                                       placePos.getZ(), footId);
            context.notifyBlockChanged(headPos.getX(), headPos.getY(),
                                       headPos.getZ(), headId);
        }
        if (!context.creative) {
            if (context.stack->count > 1) --context.stack->count;
            else *context.stack = inventory::ItemStack();
            if (context.notifyStackChanged) context.notifyStackChanged();
        }
        context.placedX = placePos.getX();
        context.placedY = placePos.getY();
        context.placedZ = placePos.getZ();
        return ActionResult::SUCCESS;
    }

    std::uint16_t blockId;
    if (*def->block == "minecraft:respawn_anchor") {
        // Java RespawnAnchorBlock is placed at charge=0. The generic
        // getId(path) fallback would otherwise reuse a charged runtime
        // variant and make creative placements appear already full.
        blockId = static_cast<std::uint16_t>(
            block::Blocks::stateId(*def->block, {{"charges", "0"}}));
    } else {
        blockId = static_cast<std::uint16_t>(block::Blocks::getId(*def->block));
    }
    // Java GrassPathBlock/FarmlandBlock.getPlacementState: the path can't
    // exist under a solid block, so dirt is placed instead.
    if (*def->block == "minecraft:grass_path" ||
        *def->block == "minecraft:dirt_path" ||
        *def->block == "minecraft:farmland") {
        const std::uint16_t above = context.world->getBlock(
            placePos.getX(), placePos.getY() + 1, placePos.getZ());
        if (above != 0) {
            const auto& aboveDef = block::Blocks::fromRawId(above);
            const bool fenceGate = aboveDef.name.size() > 12 &&
                aboveDef.name.compare(aboveDef.name.size() - 12, 12,
                                       "fence_gate") == 0;
            if (aboveDef.solid && !fenceGate)
                blockId = static_cast<std::uint16_t>(
                    block::Blocks::getId("minecraft:dirt"));
        }
    }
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
    context.placedX = placePos.getX();
    context.placedY = placePos.getY();
    context.placedZ = placePos.getZ();
    return ActionResult::SUCCESS;
}

} // namespace item
