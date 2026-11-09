#pragma once

#include "world/structure/StructureContext.h"

namespace world::structure {

/**
 * MineshaftGenerator — faithful port of Java's
 * net.minecraft.structure.MineshaftGenerator (1.14 reference in
 * minecraftsource) plus the MineshaftFeature start logic.
 *
 * Java generates a MineshaftRoom root piece per qualifying chunk
 * (ChunkRandom.setStructureSeed + biome probability 0.004), then grows
 * MineshaftCorridor / MineshaftCrossing / MineshaftStairs children
 * recursively (depth <= 8, 80-block reach). Each piece stamps terrain
 * through StructurePiece helpers (fillWithOutline, random thresholds,
 * under-sea-level checks).
 *
 * Like the other generators here, every snapshot re-derives the same
 * starts deterministically and stamps only pieces overlapping its own
 * volume; piece reads outside the volume behave like Java's per-chunk
 * clip (air).
 */
class MineshaftGenerator {
public:
    static void generate(StructureContext& context);
};

} // namespace world::structure
