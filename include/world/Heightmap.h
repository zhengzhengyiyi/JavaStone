#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace world {

/**
 * Heightmap tracks the highest block of a given predicate type per column.
 * Mirrors Java's net.minecraft.world.Heightmap.
 *
 * Java stores height in a PackedIntegerArray (9-bit values, 256 entries
 * per 16×16 chunk). We store a flat array of int16_t indexed by (x + z*width).
 *
 * The four Type values that matter for world generation:
 *   WORLD_SURFACE_WG  – any non-air block (used by feature placement, tree checks)
 *   WORLD_SURFACE     – any non-air block (client-side, same predicate)
 *   OCEAN_FLOOR_WG    – any block whose material blocksMovement (no water)
 *   OCEAN_FLOOR       – same, live-world version
 */
class Heightmap {
public:
    enum class Type {
        WORLD_SURFACE_WG,   ///< Highest non-air block (including water) — worldgen
        WORLD_SURFACE,      ///< Highest non-air block — client
        OCEAN_FLOOR_WG,     ///< Highest solid (movement-blocking) block — worldgen
        OCEAN_FLOOR,        ///< Highest solid block — live world
        MOTION_BLOCKING,    ///< Solid or fluid
        MOTION_BLOCKING_NO_LEAVES ///< Solid or fluid, excluding leaves
    };

    /**
     * Build heightmaps for a flat block volume.
     *
     * @param blocks   Block ID array indexed as (y*depth+z)*width+x, y=0 is minY.
     * @param width    Width of the volume (X).
     * @param depth    Depth of the volume (Z).
     * @param height   Height of the volume (Y layers).
     * @param minY     World Y of layer 0.
     * @param type     Which heightmap predicate to apply.
     * @param solidIds Set of block IDs considered solid/movement-blocking. Pass
     *                 nullptr to use the default (any non-zero = non-air).
     *
     * @return Flat array of size width*depth. Entry (x + z*width) is the
     *         world-Y of the topmost block satisfying the predicate, +1 (i.e.
     *         the Y a block *above* the surface would occupy), or minY if none.
     */
    static std::vector<int> build(
        const std::vector<std::uint16_t>& blocks,
        int width, int depth, int height, int minY,
        Type type,
        const std::function<bool(std::uint16_t)>* predicate = nullptr);

    /**
     * Get the surface Y for column (x, z) from a previously built heightmap.
     * Returns the Y of the topmost matching block (not +1, unlike Java's
     * internal storage — this is more convenient for placement code).
     */
    static int getSurface(const std::vector<int>& heightmap, int x, int z, int width);
};

} // namespace world
