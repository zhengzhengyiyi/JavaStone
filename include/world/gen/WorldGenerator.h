#pragma once

#include "world/WorldSaveHandler.h"
#include "world/level/LevelProperties.h"

namespace world {
namespace gen {

/**
 * Generates and saves initial spawn chunks for a newly created world.
 */
void generateAndSaveSpawnChunks(WorldSaveHandler& worldSaveHandler, level::LevelProperties& levelProperties);

} // namespace gen
} // namespace world
