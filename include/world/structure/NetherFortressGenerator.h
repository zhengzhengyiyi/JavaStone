#pragma once

#include <cstdint>
#include <utility>

namespace world::structure {

struct StructureContext;

// Faithful port of Java's NetherFortressGenerator + NetherFortressFeature
// placement: per 16-chunk region a seeded roll gives a 1/3 chance at a
// fortress whose start chunk sits at region*16 + 4 + rand(8) per axis.
// The start is a BridgeCrossing platform at y=64 that grows a weighted
// graph of 13 piece types out to ~112 blocks, then shifts into the
// 48..70 Y band — matching the Java reference.
class NetherFortressGenerator {
public:
    static void generate(StructureContext& context);

    // Java NetherFortressFeature.shouldStartAt: true when (chunkX,chunkZ)
    // is the fortress start chunk of its 16-chunk region.
    static bool isFortressStartChunk(std::int64_t seed, int chunkX,
                                     int chunkZ);

    // The region's fortress start chunk regardless of which chunk is
    // queried (INT32_MIN pair when the region has none) — for /locate.
    static std::pair<int, int> fortressStartForRegion(std::int64_t seed,
                                                      int chunkX, int chunkZ);
};

} // namespace world::structure
