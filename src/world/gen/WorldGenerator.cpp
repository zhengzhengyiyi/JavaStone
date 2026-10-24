#include "world/gen/WorldGenerator.h"
#include "world/ChunkSerializer.h"
#include "world/storage/RegionFile.h"
#include "util/math/ChunkPos.h"

#include <filesystem>
#include <iostream>
#include <map>
#include <memory>
#include <string>

namespace world {
namespace gen {

void generateAndSaveSpawnChunks(WorldSaveHandler& worldSaveHandler, level::LevelProperties& levelProperties) {
    const std::filesystem::path regionDir = worldSaveHandler.getWorldDir() / "region";
    std::error_code ec;
    std::filesystem::create_directories(regionDir, ec);

    const int spawnChunkRadius = 3;
    std::map<std::pair<int, int>, std::unique_ptr<storage::RegionFile>> regions;

    int spawnY = 64;
    for (int chunkZ = -spawnChunkRadius; chunkZ <= spawnChunkRadius; ++chunkZ) {
        for (int chunkX = -spawnChunkRadius; chunkX <= spawnChunkRadius; ++chunkX) {
            util::math::ChunkPos chunkPos(chunkX, chunkZ);
            const int regionX = chunkPos.getRegionX();
            const int regionZ = chunkPos.getRegionZ();
            const auto key = std::make_pair(regionX, regionZ);

            auto it = regions.find(key);
            if (it == regions.end()) {
                const std::filesystem::path regionPath =
                    regionDir / ("r." + std::to_string(regionX) + "." + std::to_string(regionZ) + ".mca");
                it = regions.emplace(key, std::make_unique<storage::RegionFile>(regionPath)).first;
            }

            nbt::CompoundTag chunkTag =
                ChunkSerializer::serializeGeneratedChunk(chunkPos, levelProperties.getSeed());
            it->second->write(chunkPos, chunkTag);

            if (chunkX == 0 && chunkZ == 0) {
                // Keep spawn near sea level; surface varies with noise.
                spawnY = 72;
            }
        }
    }

    levelProperties.setSpawnX(8);
    levelProperties.setSpawnY(spawnY);
    levelProperties.setSpawnZ(8);
    worldSaveHandler.saveWorld(&levelProperties);
    std::cout << "Generated and saved spawn chunks for world '" << worldSaveHandler.getWorldName()
              << "' in " << worldSaveHandler.getWorldDir() << std::endl;
}

} // namespace gen
} // namespace world
