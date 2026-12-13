#pragma once

#include "world/structure/StructureContext.h"
#include "block/BlockClass.h"

#include <cstdint>
#include <filesystem>
#include <functional>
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
        // Structure-block metadata ("Chest"/"Sentry"/"Elytra"/...) from
        // the block-entity "nbt" tag when mode == "DATA".
        std::string metadata;
        // Palette entry is a real air block — placeAnchored can carve it.
        bool isAir = false;
        // Jigsaw block data (palette name == "minecraft:jigsaw").
        bool isJigsaw = false;
        int jigsawFacing = -1;    // Direction ordinal of JigsawOrientation.facing
        int jigsawRotation = -1;  // Direction ordinal of JigsawOrientation.rotation
        std::string jigsawName;
        std::string jigsawTarget;
        std::string jigsawPool;
        std::string jigsawFinalState;
        std::string jigsawJoint;  // "rollable" | "aligned"
    };

    // Structure entity (bastion mob templates): pos is the entity's
    // position relative to the template origin, blockPos its attachment.
    struct EntityInfo {
        double px = 0.0, py = 0.0, pz = 0.0;
        int bx = 0, by = 0, bz = 0;
        std::string id;
        std::string variant;
    };

    int sizeX = 0;
    int sizeY = 0;
    int sizeZ = 0;
    int paletteCount = 1;
    // palettes[p][state] -> raw block id (0 = air/unknown, skipped on place)
    std::vector<std::vector<std::uint16_t>> palettes;
    // paletteNames[p][state] -> block id string ("minecraft:...") for
    // entries whose paletteBlockId resolved to 0 (air/structure blocks).
    std::vector<std::vector<std::string>> paletteNames;
    // paletteProps[p][state] -> block properties (parallel to palettes).
    std::vector<std::vector<block::Properties>> paletteProps;
    std::vector<Entry> entries;
    std::vector<EntityInfo> entities;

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
               bool terrainMatch = false,
               const std::function<void(int, int, int, int,
                   const std::string&)>& onMetadata = {}) const;

    // Java-convention placement used by EndCityGenerator: the template
    // origin (0,0,0) maps to (anchorX, baseY, anchorZ) and local offsets
    // rotate about that origin — NOT the template centre like place().
    //   carveAir    : write air (0) for air entries instead of skipping
    //                 them (Java's IGNORE_AIR vs plain placement data).
    //   onMetadata  : invoked for structure-block DATA entries with
    //                 (worldX, worldY, worldZ, rotation, metadata)
    //                 before the (skipped) block write — Java
    //                 handleMetadata; rotation is the piece rotation
    //                 (Java Piece.rotation) needed for facing decisions.
    //   mirror      : Java BlockMirror as int (0=NONE, 1=LEFT_RIGHT,
    //                 2=FRONT_BACK) applied to local offsets and facing
    //                 props before rotation, like method_15168.
    //   integrity   : Java BlockRotStructureProcessor — each non-air entry
    //                 survives with probability `integrity`, decided by a
    //                 per-world-position Random (MathHelper.hashCode) so
    //                 results are identical when neighbouring chunks
    //                 regenerate the same piece. 1.0f disables it.
    void placeAnchored(StructureContext& context,
                       int anchorX, int baseY, int anchorZ,
                       int rotation, int paletteIndex,
                       bool carveAir,
                       const std::function<void(int, int, int, int,
                           const std::string&)>& onMetadata = {},
                       int mirror = 0, float integrity = 1.0f) const;
};

} // namespace world::structure
