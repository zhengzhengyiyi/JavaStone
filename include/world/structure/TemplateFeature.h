#pragma once

#include "world/structure/StructureContext.h"
#include "world/structure/StructureTemplate.h"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

class Random;

namespace world::structure {

/**
 * TemplateFeature — shared helpers for generators that stamp
 * StructureTemplate .nbt pieces into the world.
 *
 * Structure starts are spaced on a deterministic grid (like Java's
 * ConcentricRings / spaced placement). Because chunk generation is
 * stateless per 16x16 volume, every chunk re-derives the same starts
 * and stamps only the part overlapping its own volume.
 */
class TemplateFeature {
public:
    // Root directory containing the .nbt structure templates.
    static const std::filesystem::path& basePath();

    // All .nbt files under basePath()/subdir (cached).
    static const std::vector<std::filesystem::path>& listTemplates(const std::string& subdir);

    // Load a template by path relative to basePath() (e.g. "igloo/bottom.nbt").
    static std::shared_ptr<StructureTemplate> loadTemplate(const std::string& relativePath);

    // Iterate every spaced structure start whose pieces may overlap this
    // volume. `scanChunks` is the radius (in chunks) to search around the
    // volume — must cover the structure's full footprint.
    // fn(startWorldX, startWorldZ) is called once per valid start chunk.
    static void forEachStart(const StructureContext& context,
                             int spacing, int separation, int seedModifier,
                             int scanChunks,
                             const std::function<bool(int worldX, int worldZ)>& biomeOk,
                             const std::function<void(int startWorldX, int startWorldZ)>& fn,
                             bool averagePairs = false);

    // Deterministic per-start RNG for variant/rotation selection.
    static ::Random structureRandom(std::int64_t worldSeed,
                                  int startWorldX, int startWorldZ,
                                  std::int64_t salt);

    // Topmost solid terrain Y at a world column (ocean floor for oceans).
    static int groundY(const StructureContext& context, int worldX, int worldZ);

    // Stamp a template centred on a world column at terrain height.
    // surfaceOffset shifts baseY relative to the sampled ground (e.g. -1 to
    // sink a shipwreck into the seabed).
    static void placeOnGround(StructureContext& context,
                              const std::shared_ptr<StructureTemplate>& tpl,
                              int worldX, int worldZ,
                              int rotation, int paletteIndex,
                              int surfaceOffset = 0);
};

} // namespace world::structure
