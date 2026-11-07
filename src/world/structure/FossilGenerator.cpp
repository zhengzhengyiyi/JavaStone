#include "world/structure/FossilGenerator.h"

#include "world/structure/TemplateFeature.h"
#include "util/Random.h"

#include <string>

namespace world::structure {
namespace {

bool isFossilBiome(const std::string& name) {
    return name == "desert" || name == "desert_hills" || name == "desert_lakes" ||
           name == "savanna" || name == "savanna_plateau" ||
           name == "shattered_savanna" || name == "shattered_savanna_plateau" ||
           name == "swamp" || name == "swamp_hills";
}

// World-space direction the template's local +Z axis maps to under
// rotation r (matches StructureTemplate::place).
std::pair<int, int> rotatedDir(int rot) {
    switch (((rot % 4) + 4) % 4) {
        case 1: return {-1, 0};
        case 2: return {0, -1};
        case 3: return {1, 0};
        default: return {0, 1};
    }
}

} // namespace

void FossilGenerator::generate(StructureContext& context) {
    // Fossils are buried ~14 blocks below the surface: a spine of 4
    // segments with a skull at the end.
    TemplateFeature::forEachStart(
        context,
        /*spacing*/ 32, /*separation*/ 8, /*seedModifier*/ 14357921,
        /*scanChunks*/ 4,
        [&](int wx, int wz) {
            return isFossilBiome(context.biomeAt(wx, wz).name);
        },
        [&](int startWorldX, int startWorldZ) {
            ::Random rng = TemplateFeature::structureRandom(
                context.worldSeed, startWorldX, startWorldZ, 0xF0511);
            if (rng.nextInt(28) != 0) return; // rare

            const bool coal = rng.nextInt(2) == 0;
            const int rot = rng.nextInt(4);
            const auto [dx, dz] = rotatedDir(rot);

            auto spine1 = TemplateFeature::loadTemplate(
                std::string("fossil/spine_1") + (coal ? "_coal" : "") + ".nbt");
            auto spine2 = TemplateFeature::loadTemplate(
                std::string("fossil/spine_2") + (coal ? "_coal" : "") + ".nbt");
            auto spine3 = TemplateFeature::loadTemplate(
                std::string("fossil/spine_3") + (coal ? "_coal" : "") + ".nbt");
            auto spine4 = TemplateFeature::loadTemplate(
                std::string("fossil/spine_4") + (coal ? "_coal" : "") + ".nbt");
            if (!spine1 || !spine2 || !spine3 || !spine4) return;

            const int skullN = 1 + rng.nextInt(4);
            auto skull = TemplateFeature::loadTemplate(
                "fossil/skull_" + std::to_string(skullN) +
                (coal ? "_coal" : "") + ".nbt");
            if (!skull) return;

            const int cx = startWorldX + 8;
            const int cz = startWorldZ + 8;
            const int gy = TemplateFeature::groundY(context, cx, cz);
            if (gy < 0) return;
            const int baseY = gy - 13; // buried, top ~10 below surface

            // Chain spines end-to-end along the rotated long axis, then skull.
            int cursor = 0;
            const auto placeSpine = [&](const std::shared_ptr<StructureTemplate>& t) {
                const int wx = cx + dx * cursor;
                const int wz = cz + dz * cursor;
                const int half = t->sizeZ / 2;
                // place() centres on (wx,wz); advance by full length minus overlap
                t->place(context, wx, baseY, wz, rot, 0);
                cursor += t->sizeZ - 2;
                (void)half;
            };
            placeSpine(spine1); placeSpine(spine2);
            placeSpine(spine3); placeSpine(spine4);
            skull->place(context, cx + dx * cursor, baseY, cz + dz * cursor, rot, 0);
        });
}

} // namespace world::structure
