#pragma once

#include <cstdint>
#include <utility>
#include <vector>

namespace world::structure {

struct StructureContext;

// Faithful port of Java's StrongholdGenerator (1.15): a Start
// SpiralStaircase grows a weighted piece graph (corridors, prison
// halls, turns, square rooms, stairs, five-way crossings, chest
// corridors, library, portal room) with Java's attach rules, depth and
// per-type caps, and the 112-block limit; the union is then shifted so
// its top lands in Java's method_14978 band, re-rolled until a
// PortalRoom exists — same as Java's Start.initialize().
//
// Placement follows StrongholdFeature.initialize(): concentric rings
// (ChunkGeneratorConfig defaults: distance 32, count 128, spread 3).
class StrongholdGenerator {
public:
    // Java ChunkGeneratorConfig defaults.
    static constexpr int kStrongholdDistance = 32;
    static constexpr int kStrongholdCount = 128;
    static constexpr int kStrongholdSpread = 3;

    // Chunk-space margin around a start chunk that the complex can
    // occupy (the stamp clips writes to the current chunk anyway).
    static constexpr int kFootprintChunks = 8;

    struct StartChunk {
        int x;
        int z;
    };

    // All stronghold start chunks for a world seed (cached).
    static const std::vector<StartChunk>& startChunks(std::int64_t worldSeed);
    static bool isStartChunk(std::int64_t worldSeed, int chunkX, int chunkZ);

    static void generate(StructureContext& context);
};

} // namespace world::structure
