#include "world/structure/NetherFossilGenerator.h"

#include "world/gen/NetherBiomeRegistry.h"
#include "world/structure/StructureFeature.h"
#include "world/structure/TemplateFeature.h"
#include "util/Random.h"

#include <cstdint>
#include <string>

namespace world::structure {
namespace {

constexpr int kSpacing = 2;
constexpr int kSeparation = 1;
constexpr int kSeedModifier = 14357921; // Java StructuresConfig NETHER_FOSSIL
constexpr int kScanChunks = 2;          // fossils are ~20 blocks wide

const char* const kFossils[] = {
    "nether_fossils/fossil_1",  "nether_fossils/fossil_2",
    "nether_fossils/fossil_3",  "nether_fossils/fossil_4",
    "nether_fossils/fossil_5",  "nether_fossils/fossil_6",
    "nether_fossils/fossil_7",  "nether_fossils/fossil_8",
    "nether_fossils/fossil_9",  "nether_fossils/fossil_10",
    "nether_fossils/fossil_11", "nether_fossils/fossil_12",
    "nether_fossils/fossil_13", "nether_fossils/fossil_14",
};

} // namespace

void NetherFossilGenerator::generate(StructureContext& context) {
    constexpr int CHUNK = 16;
    const int firstChunkX =
        StructureFeature::floorDiv(context.originX, CHUNK) - kScanChunks;
    const int firstChunkZ =
        StructureFeature::floorDiv(context.originZ, CHUNK) - kScanChunks;
    const int lastChunkX = StructureFeature::floorDiv(
                               context.originX + context.width - 1, CHUNK) +
                           kScanChunks;
    const int lastChunkZ = StructureFeature::floorDiv(
                               context.originZ + context.depth - 1, CHUNK) +
                           kScanChunks;

    for (int chunkX = firstChunkX; chunkX <= lastChunkX; ++chunkX) {
        for (int chunkZ = firstChunkZ; chunkZ <= lastChunkZ; ++chunkZ) {
            const auto [startX, startZ] = StructureFeature::getSpacedStartChunk(
                context.worldSeed, chunkX, chunkZ, kSpacing, kSeparation,
                kSeedModifier);
            if (chunkX != startX || chunkZ != startZ) continue;

            const int startWorldX = startX * CHUNK;
            const int startWorldZ = startZ * CHUNK;

            // Java gates on the biome at the start chunk (soul sand
            // valley is the only 1.16 biome with NETHER_FOSSIL).
            const auto biome = gen::netherBiomeForCoordinates(
                context.worldSeed, startWorldX + 8, startWorldZ + 8);
            if (biome.id != gen::NetherBiomeId::SoulSandValley) continue;

            ::Random rng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ, 0xF0512);

            // Java Start.init: random column inside the start chunk,
            // random height between sea level (32) and maxY-2, then a
            // downward scan for the first air cell over soul sand or a
            // solid block. The scan needs the full column which may sit
            // in a neighbouring chunk, so the height is derived
            // deterministically from the start instead — fossils still
            // land buried in the netherrack band.
            const int k = startWorldX + rng.nextInt(16);
            const int l = startWorldZ + rng.nextInt(16);
            const int seaLevel = 32;
            const int maxY = 128;
            const int n = seaLevel + rng.nextInt(maxY - 2 - seaLevel);

            const char* name = kFossils[rng.nextInt(14)];
            const int rot = rng.nextInt(4);
            auto tpl = TemplateFeature::loadTemplate(
                std::string(name) + ".nbt");
            if (!tpl) continue;

            // Template origin anchors at (k, n, l); Java rotates about
            // ORIGIN with IGNORE_AIR_AND_STRUCTURE_BLOCKS (air skipped,
            // structure blocks removed, nothing carved).
            tpl->placeAnchored(context, k, n, l, rot, 0,
                               /*carveAir*/ false);
        }
    }
}

} // namespace world::structure
