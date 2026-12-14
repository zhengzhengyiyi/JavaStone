#include "world/structure/ShipwreckGenerator.h"

#include "world/ChestLoot.h"
#include "world/ChunkSerializer.h"
#include "world/structure/TemplateFeature.h"
#include "util/Random.h"

#include <algorithm>
#include <string>
#include <vector>

namespace world::structure {
namespace {

// Java ShipwreckGenerator.BEACHED_TEMPLATES / REGULAR_TEMPLATES — the
// template is picked uniformly from these lists (degraded variants are
// separate entries, not a post-roll).
const char* const kBeachedTemplates[] = {
    "with_mast",
    "sideways_full", "sideways_fronthalf", "sideways_backhalf",
    "rightsideup_full", "rightsideup_fronthalf", "rightsideup_backhalf",
    "with_mast_degraded",
    "rightsideup_full_degraded", "rightsideup_fronthalf_degraded",
    "rightsideup_backhalf_degraded",
};
const char* const kRegularTemplates[] = {
    "with_mast",
    "upsidedown_full", "upsidedown_fronthalf", "upsidedown_backhalf",
    "sideways_full", "sideways_fronthalf", "sideways_backhalf",
    "rightsideup_full", "rightsideup_fronthalf", "rightsideup_backhalf",
    "with_mast_degraded",
    "upsidedown_full_degraded", "upsidedown_fronthalf_degraded",
    "upsidedown_backhalf_degraded",
    "sideways_full_degraded", "sideways_fronthalf_degraded",
    "sideways_backhalf_degraded",
    "rightsideup_full_degraded", "rightsideup_fronthalf_degraded",
    "rightsideup_backhalf_degraded",
};

bool isOceanName(const std::string& name) {
    return name.find("ocean") != std::string::npos;
}

bool isShipwreckBiome(const std::string& name) {
    // Java: every ocean biome + BeachBiome/SnowyBeachBiome (beached).
    // Stone shore has no SHIPWRECK structure feature.
    return isOceanName(name) || name == "beach" || name == "snowy_beach";
}

bool isBeachedBiome(const std::string& name) {
    return name == "beach" || name == "snowy_beach";
}

} // namespace

void ShipwreckGenerator::generate(StructureContext& context) {
    TemplateFeature::forEachStart(
        context,
        /*spacing*/ 24, /*separation*/ 4, /*seedModifier*/ 165745295,
        /*scanChunks*/ 3,
        [&](int wx, int wz) {
            return isShipwreckBiome(context.biomeAt(wx, wz).name);
        },
        [&](int startWorldX, int startWorldZ) {
            const std::string& biomeName =
                context.biomeAt(startWorldX + 8, startWorldZ + 8).name;
            const bool beached = isBeachedBiome(biomeName);

            ::Random rng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ, 0x5B17E1);
            const char* const* tables = beached ? kBeachedTemplates : kRegularTemplates;
            const int tableCount = beached
                ? static_cast<int>(std::size(kBeachedTemplates))
                : static_cast<int>(std::size(kRegularTemplates));
            const std::string file =
                std::string("shipwreck/") + tables[rng.nextInt(tableCount)] + ".nbt";

            auto tpl = TemplateFeature::loadTemplate(file);
            if (!tpl) return;

            const int cx = startWorldX + 8;
            const int cz = startWorldZ + 8;
            const int rotation = rng.nextInt(4);
            const int paletteIndex = rng.nextInt(tpl->paletteCount);

            // Java Piece.generate(): average the heightmap over the whole
            // footprint — OCEAN_FLOOR_WG for wrecks, and for beached ships
            // the MINIMUM WORLD_SURFACE_WG minus half the height (minus a
            // small random) so the hull sits half-buried on the beach.
            int baseY;
            {
                const int hx = std::max(tpl->sizeX, tpl->sizeZ);
                const int hz = hx;
                const int x0 = cx - hx / 2, z0 = cz - hz / 2;
                long sum = 0;
                int minSurf = 1 << 30;
                int n = 0;
                for (int dx = 0; dx < hx; dx += 3) {
                    for (int dz = 0; dz < hz; dz += 3) {
                        const int wx = x0 + dx, wz = z0 + dz;
                        if (beached) {
                            const int sy = world::ChunkSerializer::surfaceYAfterCaves(
                                context.worldSeed, wx, wz);
                            minSurf = std::min(minSurf, sy);
                        } else {
                            sum += world::ChunkSerializer::surfaceYAfterCavesSolid(
                                context.worldSeed, wx, wz);
                        }
                        ++n;
                    }
                }
                if (beached) {
                    baseY = (minSurf == (1 << 30) ? 63 : minSurf)
                            - tpl->sizeY / 2 - rng.nextInt(3);
                } else {
                    baseY = n > 0 ? static_cast<int>(sum / n) : 45;
                }
            }

            tpl->place(context, cx, baseY, cz, rotation, paletteIndex, false,
                       [&](int wx, int wy, int wz, int, const std::string& meta) {
                // Java ShipwreckGenerator.Piece.handleMetadata — the DATA
                // marker sits one block above its chest.
                const char* table = nullptr;
                if (meta == "map_chest") table = "chests/shipwreck_map";
                else if (meta == "treasure_chest") table = "chests/shipwreck_treasure";
                else if (meta == "supply_chest") table = "chests/shipwreck_supply";
                if (table)
                    world::ChestLoot::record(context.dimension, wx, wy - 1, wz, table,
                                      context.worldSeed);
            });
        });
}

} // namespace world::structure
