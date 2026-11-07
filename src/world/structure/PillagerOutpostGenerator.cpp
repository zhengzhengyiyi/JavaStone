#include "world/structure/PillagerOutpostGenerator.h"

#include "block/Blocks.h"
#include "world/structure/TemplateFeature.h"
#include "util/Random.h"

#include <cmath>
#include <string>

namespace world::structure {
namespace {

bool isOutpostBiome(const std::string& name) {
    return name == "plains" || name == "sunflower_plains" ||
           name == "desert" || name == "desert_hills" || name == "desert_lakes" ||
           name == "savanna" || name == "savanna_plateau" ||
           name == "shattered_savanna" || name == "shattered_savanna_plateau" ||
           name == "taiga" || name == "taiga_hills" || name == "taiga_mountains" ||
           name == "snowy_tundra" || name == "snowy_taiga" ||
           name == "snowy_taiga_hills" || name == "snowy_taiga_mountains";
}

} // namespace

void PillagerOutpostGenerator::generate(StructureContext& context) {
    // The Java outpost is a jigsaw assembly; base_plate.nbt only contains
    // jigsaw connectors, so we stamp a procedural dark-oak platform and
    // place the watchtower + feature pieces on top of it.
    TemplateFeature::forEachStart(
        context,
        /*spacing*/ 32, /*separation*/ 8, /*seedModifier*/ 165745296,
        /*scanChunks*/ 3,
        [&](int wx, int wz) {
            return isOutpostBiome(context.biomeAt(wx, wz).name);
        },
        [&](int startWorldX, int startWorldZ) {
            ::Random rng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ, 0x0F15A9);
            if (rng.nextInt(20) != 0) return; // ~5%

            const int cx = startWorldX + 8;
            const int cz = startWorldZ + 8;
            const int gy = TemplateFeature::groundY(context, cx, cz);
            if (gy < 0) return;

            const int rot = rng.nextInt(4);
            const std::uint16_t planks =
                static_cast<std::uint16_t>(block::Blocks::getId("dark_oak_planks"));
            const std::uint16_t cobble =
                static_cast<std::uint16_t>(block::Blocks::getId("cobblestone"));

            // 9x9 platform: cobblestone rim, dark-oak plank deck, sunk one
            // block into the ground so edges don't float on slopes.
            for (int dz = -4; dz <= 4; ++dz) {
                for (int dx = -4; dx <= 4; ++dx) {
                    const bool rim = std::abs(dx) == 4 || std::abs(dz) == 4;
                    const int lx = cx + dx - context.originX;
                    const int lz = cz + dz - context.originZ;
                    const int ly = gy - context.minY;
                    if (lx < 0 || lx >= context.width || lz < 0 || lz >= context.depth ||
                        ly < 0 || ly >= context.height) continue;
                    context.blocks[(static_cast<std::size_t>(ly) * context.depth + lz) *
                                       context.width + lx] = rim ? cobble : planks;
                }
            }

            auto towerName = rng.nextInt(2) == 0
                ? "pillager_outpost/watchtower.nbt"
                : "pillager_outpost/watchtower_overgrown.nbt";
            if (auto tower = TemplateFeature::loadTemplate(towerName)) {
                tower->place(context, cx, gy + 1, cz, rot, 0);
            }

            // Feature ring — deterministic offsets rotated with the base.
            static const char* features[] = {
                "feature_cage1.nbt", "feature_cage2.nbt", "feature_tent1.nbt",
                "feature_tent2.nbt", "feature_logs.nbt", "feature_targets.nbt"};
            const int count = 2 + rng.nextInt(3);
            for (int i = 0; i < count; ++i) {
                auto feat = TemplateFeature::loadTemplate(
                    std::string("pillager_outpost/") + features[rng.nextInt(6)]);
                if (!feat) continue;
                const double angle = (i * 2.0 * 3.14159265 / count) + rng.nextFloat() * 0.6;
                const int dist = 9 + rng.nextInt(3);
                int ox = static_cast<int>(std::cos(angle) * dist);
                int oz = static_cast<int>(std::sin(angle) * dist);
                switch (rot) {
                    case 1: { int t = ox; ox = -oz; oz = t; break; }
                    case 2: ox = -ox; oz = -oz; break;
                    case 3: { int t = ox; ox = oz; oz = -t; break; }
                    default: break;
                }
                feat->place(context, cx + ox, gy + 1, cz + oz, rot, 0);
            }
        });
}

} // namespace world::structure
