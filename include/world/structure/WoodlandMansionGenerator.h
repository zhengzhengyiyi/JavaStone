#pragma once

#include <cstdint>

namespace world::structure {

struct StructureContext;

class WoodlandMansionGenerator {
public:
    // Simplified Java WoodlandMansionFeature: a dark-forest mansion
    // assembled from the woodland_mansion/*.nbt room pieces on an 8-block
    // grid — 1x1/1x2/2x2 rooms, a tiled flat roof, the entrance piece,
    // and vindicator/evoker structure spawns (Java's monster rooms).
    // Java's StructurePiece graph (WoodlandMansionPieces) is not ported;
    // the pieces are stamped directly like VillageGenerator does.
    static void generate(StructureContext& context);

    // Java Start.initialize's terrain gate: returns false when the lowest
    // of the four ±5-block corner surface heights is below y=60 (the
    // mansion is rejected there). Used by /locate so it only reports
    // starts that will actually generate.
    static bool startHeightValid(std::int64_t worldSeed,
                                 int startWorldX, int startWorldZ);
};

} // namespace world::structure
