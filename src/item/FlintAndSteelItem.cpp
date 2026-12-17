#include "item/FlintAndSteelItem.h"

#include "block/Blocks.h"
#include "server/world/ServerWorld.h"
#include "util/math/Direction.h"

#include <algorithm>
#include <array>
#include <iostream>
#include <string>
#include <unordered_map>
#include <vector>

namespace item {
namespace {

const block::BlockDefinition& defAt(::server::world::ServerWorld& world,
                                    int x, int y, int z) {
    return block::Blocks::fromRawId(world.getBlock(x, y, z));
}

bool isObsidian(::server::world::ServerWorld& world, int x, int y, int z) {
    return defAt(world, x, y, z).name == "minecraft:obsidian";
}

} // namespace

ActionResult FlintAndSteelItem::useOnBlock(ItemUsageContext& context) {
    if (!context.world) return ActionResult::FAIL;
    if (tryIgnitePortal(context)) return ActionResult::SUCCESS;
    if (lightCampfire(context)) return ActionResult::SUCCESS;
    if (placeFire(context)) return ActionResult::SUCCESS;
    return ActionResult::FAIL;
}

bool FlintAndSteelItem::lightCampfire(ItemUsageContext& context) {
    ::server::world::ServerWorld& world = *context.world;
    const std::uint16_t cur =
        world.getBlock(context.blockX, context.blockY, context.blockZ);
    const auto& def = block::Blocks::fromRawId(cur);
    if (def.name != "minecraft:campfire" &&
        def.name != "minecraft:soul_campfire")
        return false;
    // Java checks the LIT property on the clicked state; ours is the
    // state key ("facing=X;lit=Y"). Only an unlit campfire lights.
    const std::string key = block::Blocks::stateKeyOf(
        static_cast<block::BlockId>(cur));
    if (key.find("lit=false") == std::string::npos) return false;
    std::unordered_map<std::string, std::string> props;
    std::size_t pos = 0;
    while (pos < key.size()) {
        const auto semi = key.find(';', pos);
        const auto eq = key.find('=', pos);
        if (eq == std::string::npos) break;
        props.emplace(key.substr(pos, eq - pos),
                      key.substr(eq + 1,
                          semi == std::string::npos
                              ? std::string::npos : semi - eq - 1));
        if (semi == std::string::npos) break;
        pos = semi + 1;
    }
    props["lit"] = "true";
    const std::uint16_t litId = static_cast<std::uint16_t>(
        block::Blocks::stateId(def.name, props));
    if (litId == 0) return false;
    if (!world.setBlock(context.blockX, context.blockY, context.blockZ, litId))
        return false;
    if (context.notifyBlockChanged)
        context.notifyBlockChanged(context.blockX, context.blockY,
                                   context.blockZ, litId);
    return true;
}

bool FlintAndSteelItem::placeFire(ItemUsageContext& context) {
    ::server::world::ServerWorld& world = *context.world;
    using ::util::math::Direction;
    const Direction face = static_cast<Direction>(context.face);

    const int fx = context.blockX + ::util::math::DirectionUtils::getOffsetX(face);
    const int fy = context.blockY + ::util::math::DirectionUtils::getOffsetY(face);
    const int fz = context.blockZ + ::util::math::DirectionUtils::getOffsetZ(face);

    const auto& target = defAt(world, fx, fy, fz);
    // Java FireBlock: the cell must be replaceable (air or non-solid plant)
    // and must not already contain a fluid.
    if (target.solid || target.fluid) return false;
    // Fire needs support: solid block below, or the clicked block itself
    // (always adjacent since the target is the face neighbour).
    const auto& below = defAt(world, fx, fy - 1, fz);
    const auto& clicked = defAt(world, context.blockX, context.blockY, context.blockZ);
    if (!below.solid && !clicked.solid) return false;

    // Java AbstractFireBlock.getState: a soul-fire base block (soul sand
    // or soul soil — BlockTags.SOUL_FIRE_BASE_BLOCKS) under the fire cell
    // turns the placement into SOUL_FIRE, a stateless block.
    if (below.name == "minecraft:soul_sand" ||
        below.name == "minecraft:soul_soil") {
        const std::uint16_t soulFireId = static_cast<std::uint16_t>(
            block::Blocks::stateId("minecraft:soul_fire", {}));
        if (soulFireId == 0 || !world.setBlock(fx, fy, fz, soulFireId))
            return false;
        if (context.notifyBlockChanged)
            context.notifyBlockChanged(fx, fy, fz, soulFireId);
        // Soul fire never burns out (no scheduled tick in Java).
        return true;
    }

    // Java fire connection props pick floor/side/up models in the
    // multipart blockstate; a simplified version: ground fire has all
    // flags false, wall fire sets the direction of its support block.
    std::unordered_map<std::string, std::string> props;
    auto setDir = [&](const char* name, bool v) { props[name] = v ? "true" : "false"; };
    for (const char* d : {"north", "east", "south", "west", "up"})
        setDir(d, false);
    switch (face) {
        case Direction::UP: break;                       // floor fire
        case Direction::DOWN: props["up"] = "true"; break; // ceiling fire
        case Direction::NORTH: props["south"] = "true"; break;
        case Direction::SOUTH: props["north"] = "true"; break;
        case Direction::WEST:  props["east"] = "true"; break;
        case Direction::EAST:  props["west"] = "true"; break;
    }
    const std::uint16_t fireId =
        static_cast<std::uint16_t>(block::Blocks::stateId("minecraft:fire", props));
    if (fireId == 0) return false;
    if (!world.setBlock(fx, fy, fz, fireId)) return false;
    if (context.notifyBlockChanged)
        context.notifyBlockChanged(fx, fy, fz, fireId);
    // Burn-out countdown (Java FireBlock scheduled ticks, simplified).
    world.igniteFire(fx, fy, fz, 600 + (fx * 31 + fy * 17 + fz * 13) % 600);
    return true;
}

bool FlintAndSteelItem::tryIgnitePortal(ItemUsageContext& context) {
    ::server::world::ServerWorld& world = *context.world;
    const int bx = context.blockX, by = context.blockY, bz = context.blockZ;
    if (!isObsidian(world, bx, by, bz)) return false;

    // Java NetherPortalSizer, simplified: the clicked obsidian may belong to
    // a frame; the portal interior is the air rectangle in the frame plane
    // whose border is obsidian on all four sides. Cell offsets are (u, v)
    // in the frame plane plus a normal-axis offset n (always 0 here).
    for (int normalAxis = 0; normalAxis < 2; ++normalAxis) {
        const int uAxis = 1 - normalAxis; // other horizontal axis
        // Offset of a plane cell relative to the clicked obsidian.
        auto planePos = [&](int u, int v) {
            int x = bx, y = by + v, z = bz;
            if (uAxis == 0) x += u; else z += u;
            return std::array<int, 3>{x, y, z};
        };
        auto portalCellAt = [&](int u, int v) {
            const auto p = planePos(u, v);
            const std::uint16_t id = world.getBlock(p[0], p[1], p[2]);
            if (id == 0) return true;
            return block::Blocks::fromRawId(id).name == "minecraft:nether_portal";
        };
        auto frameAt = [&](int u, int v) {
            const auto p = planePos(u, v);
            return isObsidian(world, p[0], p[1], p[2]);
        };

        // The interior anchors are the clicked obsidian's in-plane air
        // neighbours: +/-u and +/-y.
        for (int step = 0; step < 4; ++step) {
            const int au = (step == 0) ? -1 : (step == 1) ? 1 : 0;
            const int av = (step == 2) ? -1 : (step == 3) ? 1 : 0;
            if (!portalCellAt(au, av)) continue;

            // Maximal air run through the anchor along u at v=av. Java's
            // NetherPortalSizer never looks further than the maximum frame
            // size (21) from the anchor — without the cap the run scans
            // across the whole world and every getBlock on an unsent chunk
            // generates terrain synchronously (the ignition freeze).
            int u0 = au, u1 = au;
            while (u0 - 1 >= au - 21 && portalCellAt(u0 - 1, av)) --u0;
            while (u1 + 1 <= au + 21 && portalCellAt(u1 + 1, av)) ++u1;
            // v-extent: every row in [u0,u1] must be portal cells.
            auto rowOpen = [&](int v) {
                for (int u = u0; u <= u1; ++u)
                    if (!portalCellAt(u, v)) return false;
                return true;
            };
            int v0 = av, v1 = av;
            while (v0 - 1 >= av - 21 && rowOpen(v0 - 1)) --v0;
            while (v1 + 1 <= av + 21 && rowOpen(v1 + 1)) ++v1;
            const int w = u1 - u0 + 1, h = v1 - v0 + 1;
            if (w < 2 || h < 3 || w > 21 || h > 21) continue;

            // Frame check: obsidian lines all four edges. The four corner
            // cells are NOT required — a minimal 2x3 portal needs only the
            // 10 non-corner frame blocks.
            bool framed = true;
            for (int v = v0; v <= v1 && framed; ++v) {
                if (!frameAt(u0 - 1, v) || !frameAt(u1 + 1, v)) framed = false;
            }
            for (int u = u0; u <= u1 && framed; ++u) {
                if (!frameAt(u, v0 - 1) || !frameAt(u, v1 + 1)) framed = false;
            }
            if (!framed) continue;

            // Light it: fill the interior with portal blocks. Java's
            // NetherPortalBlock.AXIS is the horizontal axis the portal
            // plane SPANS (PortalForcer: af == 0 ? Z : X) — i.e. uAxis,
            // not the frame normal.
            const std::string axis = uAxis == 0 ? "x" : "z";
            const std::uint16_t portalId = static_cast<std::uint16_t>(
                block::Blocks::stateId("minecraft:nether_portal",
                                       {{"axis", axis}}));
            if (portalId == 0) return false;
            for (int v = v0; v <= v1; ++v) {
                for (int u = u0; u <= u1; ++u) {
                    const auto p = planePos(u, v);
                    const std::uint16_t current = world.getBlock(p[0], p[1], p[2]);
                    if (current == portalId) continue;
                    if (!world.setBlock(p[0], p[1], p[2], portalId)) continue;
                    if (context.notifyBlockChanged)
                        context.notifyBlockChanged(p[0], p[1], p[2], portalId);

                    // std::cout << "aaa" << std::endl;
                }
                // std::cout << "bbb" << std::endl;
            }
            // std::cout << "ccc" << std::endl;
            return true;
        }
    }
    return false;
}

} // namespace item
