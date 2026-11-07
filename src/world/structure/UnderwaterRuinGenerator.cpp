#include "world/structure/UnderwaterRuinGenerator.h"

#include "world/structure/TemplateFeature.h"
#include "util/Random.h"

#include <string>

namespace world::structure {
namespace {

bool isOcean(const std::string& name) {
    return name.find("ocean") != std::string::npos;
}

} // namespace

void UnderwaterRuinGenerator::generate(StructureContext& context) {
    // Small (6x7x7), medium warm (6x7x7) and big (16x16x16) ruins on the
    // ocean floor. Pick any template from the underwater_ruin folder.
    const auto& files = TemplateFeature::listTemplates("underwater_ruin");
    if (files.empty()) return;

    TemplateFeature::forEachStart(
        context,
        /*spacing*/ 16, /*separation*/ 4, /*seedModifier*/ 14357921,
        /*scanChunks*/ 2,
        [&](int wx, int wz) {
            return isOcean(context.biomeAt(wx, wz).name);
        },
        [&](int startWorldX, int startWorldZ) {
            ::Random rng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ, 0x0CEA11);
            if (rng.nextInt(8) != 0) return; // ~12% of starts

            const auto& file = files[static_cast<std::size_t>(rng.nextInt(
                static_cast<int>(files.size())))];
            auto tpl = StructureTemplate::load(file);
            if (!tpl) return;

            const int cx = startWorldX + 8;
            const int cz = startWorldZ + 8;
            // Ocean floor anchor; sink slightly so the base is embedded.
            const int gy = TemplateFeature::groundY(context, cx, cz);
            if (gy < 0) return;
            tpl->place(context, cx, gy + 1 - 1, cz, rng.nextInt(4), 0);
        });
}

} // namespace world::structure
