#include "world/Heightmap.h"

#include "block/Blocks.h"

namespace world {

// ---------------------------------------------------------------------------
// Default predicates — mirror Java's Heightmap.Type predicates
// ---------------------------------------------------------------------------
namespace {

// WORLD_SURFACE / WORLD_SURFACE_WG: any non-air block
bool isNonAir(std::uint16_t id) {
    return id != 0;
}

// OCEAN_FLOOR / OCEAN_FLOOR_WG: solid (movement-blocking) block, not fluid
bool isSolid(std::uint16_t id) {
    if (id == 0) return false;
    const block::BlockDefinition& def = block::Blocks::fromRawId(id);
    // Water / lava are fluids, not solid for ocean-floor purposes
    return def.solid && !def.fluid;
}

// MOTION_BLOCKING: solid or fluid (not air, not leaves)
bool isMotionBlocking(std::uint16_t id) {
    if (id == 0) return false;
    const block::BlockDefinition& def = block::Blocks::fromRawId(id);
    return def.solid || def.fluid;
}

// MOTION_BLOCKING_NO_LEAVES: solid or fluid, but not a leaves block
bool isMotionBlockingNoLeaves(std::uint16_t id) {
    if (!isMotionBlocking(id)) return false;
    const std::string& name = block::Blocks::fromRawId(id).name;
    return name.find("_leaves") == std::string::npos;
}

} // namespace

// ---------------------------------------------------------------------------
// Heightmap::build
// ---------------------------------------------------------------------------
std::vector<int> Heightmap::build(
        const std::vector<std::uint16_t>& blocks,
        int width, int depth, int height, int minY,
        Type type,
        const std::function<bool(std::uint16_t)>* customPredicate) {

    // Select the predicate
    std::function<bool(std::uint16_t)> pred;
    if (customPredicate) {
        pred = *customPredicate;
    } else {
        switch (type) {
            case Type::WORLD_SURFACE_WG:
            case Type::WORLD_SURFACE:
                pred = isNonAir;
                break;
            case Type::OCEAN_FLOOR_WG:
            case Type::OCEAN_FLOOR:
                pred = isSolid;
                break;
            case Type::MOTION_BLOCKING:
                pred = isMotionBlocking;
                break;
            case Type::MOTION_BLOCKING_NO_LEAVES:
                pred = isMotionBlockingNoLeaves;
                break;
        }
    }

    // Result: for each (x, z) column, the world-Y of the topmost matching block.
    // Java stores height+1 internally; we store the actual Y of the block itself
    // (one less) because callers want to place things *on top* and can add 1 themselves.
    std::vector<int> result(static_cast<std::size_t>(width) * depth,
                            minY - 1 /* sentinel = no matching block found */);

    for (int z = 0; z < depth; ++z) {
        for (int x = 0; x < width; ++x) {
            // Scan downward from the top of the volume
            for (int y = height - 1; y >= 0; --y) {
                const std::size_t idx =
                    (static_cast<std::size_t>(y) * depth + z) * width + x;
                if (pred(blocks[idx])) {
                    result[static_cast<std::size_t>(z) * width + x] = minY + y;
                    break;
                }
            }
        }
    }

    return result;
}

// ---------------------------------------------------------------------------
// Heightmap::getSurface
// ---------------------------------------------------------------------------
int Heightmap::getSurface(const std::vector<int>& heightmap, int x, int z, int width) {
    return heightmap[static_cast<std::size_t>(z) * width + x];
}

} // namespace world
