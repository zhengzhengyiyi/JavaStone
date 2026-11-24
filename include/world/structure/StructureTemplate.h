#pragma once

#include "world/structure/StructureContext.h"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace world::structure {

/**
 * StructureTemplate loads a Java-style structure .nbt file
 * (size / palette|palettes / blocks) and stamps its blocks into a
 * chunk block volume. Mirrors net.minecraft.structure.StructureTemplate.
 */
class StructureTemplate {
public:
    struct Entry {
        std::int16_t x = 0;
        std::int16_t y = 0;
        std::int16_t z = 0;
        std::uint16_t state = 0; // index into the chosen palette
        // Loot table id from the block-entity "nbt" tag ("chests/...").
        std::string lootTable;
    };

    int sizeX = 0;
    int sizeY = 0;
    int sizeZ = 0;
    int paletteCount = 1;
    // palettes[p][state] -> raw block id (0 = air/unknown, skipped on place)
    std::vector<std::vector<std::uint16_t>> palettes;
    std::vector<Entry> entries;

    // Load (and cache) a template from a .nbt file. Returns nullptr on failure.
    static std::shared_ptr<StructureTemplate> load(const std::filesystem::path& file);

    // Stamp the template into the chunk volume.
    //   centerWX/centerWZ : world coords the template's horizontal centre maps to
    //   baseY             : world Y of the template's y=0 plane
    //   rotation          : 0..3 (90-degree steps)
    //   paletteIndex      : which palette to use (for multi-palette files)
    //   terrainMatch      : when true, each column is re-anchored to the
    //                       post-carve surface height (Java's
    //                       GravityStructureProcessor/WORLD_SURFACE_WG, offset -1)
    //                       instead of using baseY uniformly.
    void place(StructureContext& context,
               int centerWX, int baseY, int centerWZ,
               int rotation, int paletteIndex,
               bool terrainMatch = false) const;
};

} // namespace world::structure
