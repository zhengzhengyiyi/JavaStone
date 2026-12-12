#pragma once

#include "world/structure/StructureContext.h"

#include <cstdint>

namespace world::structure {

/**
 * BastionRemnantGenerator — Java 1.16 jigsaw-structure port.
 *
 * Faithful translation of:
 *   net/minecraft/structure/BastionRemnantGenerator.java
 *   net/minecraft/structure/pool/StructurePoolBasedGenerator.java
 *   net/minecraft/structure/pool/SinglePoolElement.java
 *   net/minecraft/structure/Structure.java (placement + processors)
 *   net/minecraft/block/JigsawBlock.java (attachmentMatches)
 *
 * Pool tables live in data/minecraft/worldgen/bastion_pools.json
 * (auto-translated from the Java *Data classes).
 */
class BastionRemnantGenerator {
public:
    static void generate(StructureContext& context);

    // Full start-chunk test (region seed + shouldStartAt chance) for
    // /locate and chunk generation. spacing=27, separation=4,
    // salt=30084232, nextInt(5) >= 2.
    static bool isStartChunk(std::int64_t worldSeed, int chunkX, int chunkZ);
};

} // namespace world::structure
