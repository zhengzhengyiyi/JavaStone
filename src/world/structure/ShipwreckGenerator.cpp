#include "world/structure/ShipwreckGenerator.h"

#include "world/structure/TemplateFeature.h"
#include "util/Random.h"

#include <string>

namespace world::structure {
namespace {

bool isShipwreckBiome(const std::string& name) {
    return name.find("ocean") != std::string::npos ||
           name == "beach" || name == "snowy_beach" || name == "stone_shore";
}

} // namespace

void ShipwreckGenerator::generate(StructureContext& context) {
    TemplateFeature::forEachStart(
        context,
        /*spacing*/ 20, /*separation*/ 5, /*seedModifier*/ 165745295,
        /*scanChunks*/ 3,
        [&](int wx, int wz) {
            return isShipwreckBiome(context.biomeAt(wx, wz).name);
        },
        [&](int startWorldX, int startWorldZ) {
            ::Random rng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ, 0x5B17E1);
            if (rng.nextInt(10) != 0) return; // ~10% of starts

            // Variant: orientation x completeness, sometimes with mast.
            static const char* orientations[] = {
                "rightsideup", "upsidedown", "sideways"};
            static const char* parts[] = {"full", "backhalf", "fronthalf"};
            const std::string orient = orientations[rng.nextInt(3)];
            std::string file;
            if (rng.nextInt(5) == 0) {
                file = "shipwreck/with_mast";
                if (rng.nextInt(3) == 0) file += "_degraded";
            } else {
                file = "shipwreck/" + orient + "_" + parts[rng.nextInt(3)];
                if (rng.nextInt(3) == 0) file += "_degraded";
            }
            file += ".nbt";

            auto tpl = TemplateFeature::loadTemplate(file);
            if (!tpl) return;

            const int cx = startWorldX + 8;
            const int cz = startWorldZ + 8;
            // Sink one block so the keel sits in the seabed.
            TemplateFeature::placeOnGround(context, tpl, cx, cz,
                                           rng.nextInt(4), rng.nextInt(tpl->paletteCount), -1);
        });
}

} // namespace world::structure
