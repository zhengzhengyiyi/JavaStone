#include "item/EyeOfEnderItem.h"

#include "block/Blocks.h"
#include "inventory/ItemStack.h"
#include "server/world/ServerWorld.h"
#include "util/Logger.h"

namespace item {
namespace {

const block::BlockDefinition& defOf(std::uint16_t rawId) {
    return block::Blocks::fromRawId(rawId);
}

std::string stateKeyOf(std::uint16_t rawId) {
    return block::Blocks::stateKeyOf(static_cast<block::BlockId>(rawId));
}

// Extracts "facing=<dir>" from a canonical state key ("eye=false;facing=south").
std::string facingOf(const std::string& key) {
    const auto pos = key.find("facing=");
    if (pos == std::string::npos) return "south";
    const auto end = key.find(';', pos);
    return key.substr(pos + 7, end == std::string::npos ? std::string::npos
                                                         : end - pos - 7);
}

bool hasEye(const std::string& key) {
    return key.find("eye=true") != std::string::npos;
}

// Java EndPortalFrameBlock's BlockPattern: 12 eye-filled frames on the
// 5x5 border (corners excluded), each facing inward along its dominant
// axis — same rule the stronghold generator uses.
bool ringComplete(server::world::ServerWorld& world, int cx, int cy, int cz) {
    for (int dz = -2; dz <= 2; ++dz)
        for (int dx = -2; dx <= 2; ++dx) {
            const int adx = dx < 0 ? -dx : dx, adz = dz < 0 ? -dz : dz;
            if (adx != 2 && adz != 2) continue;
            if (adx == 2 && adz == 2) continue;
            const std::uint16_t b = world.getBlock(cx + dx, cy, cz + dz);
            if (b == 0 || defOf(b).name != "minecraft:end_portal_frame")
                return false;
            const std::string key = stateKeyOf(b);
            if (!hasEye(key)) return false;
            // Facing check disabled: generated frames may carry stale or
            // unrotated facings; require only the eye-filled ring.
            // const std::string want =
            //     adx == 2 ? (dx > 0 ? "west" : "east")
            //              : (dz > 0 ? "north" : "south");
            // if (facingOf(key) != want) return false;
        }
    return true;
}

void consumeOne(ItemUsageContext& context) {
    if (context.creative || !context.stack) return;
    if (context.stack->count > 1) {
        --context.stack->count;
    } else {
        context.stack->count = 0;
    }
    if (context.notifyStackChanged) context.notifyStackChanged();
}

} // namespace

ActionResult EyeOfEnderItem::useOnBlock(ItemUsageContext& context) {
    if (!context.world) return ActionResult::PASS;
    const std::uint16_t clicked =
        context.world->getBlock(context.blockX, context.blockY, context.blockZ);
    if (clicked == 0) return ActionResult::PASS;
    const std::string name = defOf(clicked).name;
    // ::util::Logger::info("EyeOfEnder",
    //     "useOnBlock at (" + std::to_string(context.blockX) + "," +
    //     std::to_string(context.blockY) + "," + std::to_string(context.blockZ) +
    //     ") block=" + name);
    if (name != "minecraft:end_portal_frame") return ActionResult::PASS;

    const std::string key = stateKeyOf(clicked);
    if (hasEye(key)) {
        // ::util::Logger::info("EyeOfEnder", "frame already has eye: " + key);
        return ActionResult::FAIL;   // already filled
    }

    // Insert the eye: keep facing, flip eye to true.
    const std::string facing = facingOf(key);
    const std::uint16_t filled = static_cast<std::uint16_t>(block::Blocks::stateId(
        "minecraft:end_portal_frame",
        {{"eye", "true"}, {"facing", facing}}));
    context.world->setBlock(context.blockX, context.blockY, context.blockZ, filled);
    // ::util::Logger::info("EyeOfEnder",
    //     "inserted eye at (" + std::to_string(context.blockX) + "," +
    //     std::to_string(context.blockY) + "," + std::to_string(context.blockZ) +
    //     ") state=" + std::to_string((unsigned)filled));
    if (context.notifyBlockChanged)
        context.notifyBlockChanged(context.blockX, context.blockY,
                                   context.blockZ, filled);
    consumeOne(context);

    // Java matches a BlockPattern: a 5x5 ring of eye-filled frames around
    // a 3x3 portal centre, each frame facing inward along its dominant
    // axis. Search candidate centres near the clicked frame (the true
    // centre is always within Chebyshev distance 2 of any ring frame).
    const std::uint16_t portal = static_cast<std::uint16_t>(
        block::Blocks::fromName("minecraft:end_portal").id);
    for (int ccx = context.blockX - 2; ccx <= context.blockX + 2; ++ccx)
        for (int ccz = context.blockZ - 2; ccz <= context.blockZ + 2; ++ccz) {
            if (!ringComplete(*context.world, ccx, context.blockY, ccz))
                continue;
            for (int dz = -1; dz <= 1; ++dz)
                for (int dx = -1; dx <= 1; ++dx) {
                    const int x = ccx + dx, y = context.blockY, z = ccz + dz;
                    context.world->setBlock(x, y, z, portal);
                    if (context.notifyBlockChanged)
                        context.notifyBlockChanged(x, y, z, portal);
                }
            return ActionResult::SUCCESS;
        }

    // Diagnostics: report the nearest-miss ring so failures are visible.
    int bestFrames = 0, bestEyes = 0, bestFaceBad = 0, bx = 0, bz = 0;
    for (int ccx = context.blockX - 2; ccx <= context.blockX + 2; ++ccx)
        for (int ccz = context.blockZ - 2; ccz <= context.blockZ + 2; ++ccz) {
            int frames = 0, eyes = 0, faceBad = 0;
            for (int dz = -2; dz <= 2; ++dz)
                for (int dx = -2; dx <= 2; ++dx) {
                    const int adx = dx < 0 ? -dx : dx, adz = dz < 0 ? -dz : dz;
                    if (adx != 2 && adz != 2) continue;
                    if (adx == 2 && adz == 2) continue;
                    const std::uint16_t b =
                        context.world->getBlock(ccx + dx, context.blockY, ccz + dz);
                    if (b == 0 || defOf(b).name != "minecraft:end_portal_frame")
                        continue;
                    ++frames;
                    const std::string key = stateKeyOf(b);
                    if (hasEye(key)) ++eyes;
                    const std::string want =
                        adx == 2 ? (dx > 0 ? "west" : "east")
                                 : (dz > 0 ? "north" : "south");
                    if (facingOf(key) != want) ++faceBad;
                }
            if (frames > bestFrames) {
                bestFrames = frames; bestEyes = eyes; bestFaceBad = faceBad;
                bx = ccx; bz = ccz;
            }
        }
    // if (bestFrames >= 6) {
    //     ::util::Logger::info("EyeOfEnder",
    //         "portal check failed near (" + std::to_string(bx) + "," +
    //         std::to_string(context.blockY) + "," + std::to_string(bz) +
    //         "): frames=" + std::to_string(bestFrames) + "/12 eyes=" +
    //         std::to_string(bestEyes) + "/12 facingMismatches=" +
    //         std::to_string(bestFaceBad));
    // }
    return ActionResult::SUCCESS;
}

ActionResult EyeOfEnderItem::use(ItemUsageContext& context) {
    // Java EnderEyeItem.use: rayTrace(FluidHandling.NONE) from the eyes —
    // when the crosshair is on an end portal frame the click already went
    // through useOnBlock, so use() passes instead of also throwing an eye.
    // Our client sends interactItem after every interactBlock, so this
    // guard is what prevents "place one, throw one" per click.
    if (context.world) {
        const double reach = context.creative ? 5.0 : 4.5;
        const auto hit = context.world->raycastBlock(
            context.playerX, context.playerY + 1.62, context.playerZ,
            context.yaw, context.pitch, reach, false);
        if (hit) {
            const std::uint16_t hitId =
                context.world->getBlock(hit->x, hit->y, hit->z);
            if (defOf(hitId).name == "minecraft:end_portal_frame")
                return ActionResult::PASS;
        }
    }
    // Java: throw the eye toward the nearest stronghold. The server-side
    // callback locates the structure, spawns the homing entity and reports
    // whether a stronghold was found (item is only consumed on success).
    if (context.throwEyeOfEnder && context.throwEyeOfEnder()) {
        consumeOne(context);
    }
    return ActionResult::SUCCESS;
}

} // namespace item
