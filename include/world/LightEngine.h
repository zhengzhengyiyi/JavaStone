#pragma once

#include <cstdint>
#include <vector>

namespace world {

// Client-side light field for one region of the world, computed like Java's
// ChunkLightProvider: sky light seeded from the region top propagates
// downward/sideways, block light BFSes outward from emissive blocks. Light
// decays by (opacity + 1) per entered block, levels clamp at 15.
//
// `blocks` layout matches WorldSnapshot::getBlock: index
// (y * sz + z) * sx + x over a sx*sy*sz region of local block ids.
struct LightField {
    int sx = 0, sy = 0, sz = 0;
    int ox = 0, oy = 0, oz = 0; // world coords of the region's min corner
    // Packed nibbles per cell: high = sky light, low = block light (0..15).
    std::vector<std::uint8_t> data;

    // Raw levels 0..1 for shading; out-of-region samples read as full sky.
    void sample(double wx, double wy, double wz, float& sky, float& block) const;
};

LightField computeLightField(const std::uint16_t* blocks,
                             int sx, int sy, int sz,
                             int originX, int originY, int originZ);

// Light opacity of a block id: 15 fully occludes, 0 transparent, small
// values for leaves/fluids. Step cost into a cell is opacity + 1.
int lightOpacityForBlock(std::uint16_t id);
// Emitted light level 0..15 (torches, lava, glowstone, ...).
int lightEmissionForBlock(std::uint16_t id);

} // namespace world
