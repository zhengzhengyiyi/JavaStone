#include "world/structure/IglooGenerator.h"

#include "world/structure/TemplateFeature.h"
#include "util/Random.h"

#include <string>

namespace world::structure {
namespace {

bool isIglooBiome(const std::string& name) {
    return name == "snowy_tundra" || name == "snowy_taiga" ||
           name == "snowy_taiga_hills" || name == "snowy_taiga_mountains" ||
           name == "snowy_mountains" || name == "ice_spikes" ||
           name == "snowy_beach" || name == "frozen_river" ||
           name == "frozen_ocean" || name == "deep_frozen_ocean";
}

} // namespace

void IglooGenerator::generate(StructureContext& context) {
    // Igloo = bottom + middle + top stacked vertically, all same rotation.
    TemplateFeature::forEachStart(
        context,
        /*spacing*/ 32, /*separation*/ 8, /*seedModifier*/ 14357618,
        /*scanChunks*/ 2,
        [&](int wx, int wz) {
            return isIglooBiome(context.biomeAt(wx, wz).name);
        },
        [&](int startWorldX, int startWorldZ) {
            ::Random rng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ, 0x1A1000);
            if (rng.nextInt(24) != 0) return; // ~4% of starts

            const int rot = rng.nextInt(4);
            const int pal = rng.nextInt(1); // single palette
            const int cx = startWorldX + 8;
            const int cz = startWorldZ + 8;

            auto bottom = TemplateFeature::loadTemplate("igloo/bottom.nbt");
            auto middle = TemplateFeature::loadTemplate("igloo/middle.nbt");
            auto top    = TemplateFeature::loadTemplate("igloo/top.nbt");
            if (!bottom || !middle || !top) return;

            const int gy = TemplateFeature::groundY(context, cx, cz);
            if (gy < 0) return;
            int y = gy + 1;
            bottom->place(context, cx, y, cz, rot, pal); y += bottom->sizeY;
            middle->place(context, cx, y, cz, rot, pal); y += middle->sizeY;
            top->place(context, cx, y, cz, rot, pal);
        });
}

} // namespace world::structure
