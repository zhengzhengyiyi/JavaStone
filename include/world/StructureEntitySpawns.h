#pragma once

#include <string>
#include <vector>

namespace world {

/**
 * Pending entity spawns recorded during chunk generation. Java spawns
 * structure entities (end-city item frames, shulkers, ...) inside
 * handleMetadata while the world is being built; our chunk gen runs on
 * worker threads and cannot touch the entity manager, so markers are
 * recorded here and drained once per animalLoop tick by the server.
 * Entries persist until consumed — a spawn is only lost if the world
 * closes within the same tick the chunk was generated.
 */
struct PendingEntitySpawn {
    int dimension = 0;      // world::Dimension ordinal
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;         // block coords of the attachment/marker cell
    std::string type;       // EntityTypes identifier ("minecraft:item_frame")
    int facing = 3;         // Java Direction id (0=down 1=up 2=north 3=south
                            // 4=west 5=east)
    std::string item;       // held item identifier ("" = empty)
    std::string variant;    // optional entity loadout/model state
};

// Safe to call from chunk-gen worker threads. Deduped by
// (dimension, position, type): the piece graph re-runs for every chunk
// a structure overlaps, so the same marker fires many times.
void recordStructureEntitySpawn(const PendingEntitySpawn& spawn);

// Drains and returns every pending spawn (server tick thread only).
std::vector<PendingEntitySpawn> drainStructureEntitySpawns();

void clearStructureEntitySpawns();

} // namespace world
