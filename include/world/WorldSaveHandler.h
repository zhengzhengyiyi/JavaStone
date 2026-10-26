#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include <filesystem>

// Forward declarations (placeholder types)
class DataFixer;
class PlayerEntity;
class CompoundTag;
class MinecraftServer;
class StructureManager;
class LevelProperties;
namespace network { struct WorldSnapshot; }

namespace world {

/**
 * WorldSaveHandler handles saving and loading world data.
 * This mirrors the Java WorldSaveHandler class from Minecraft.
 *
 * NOTE: Full implementation requires NBT (Named Binary Tag) system.
 * Current implementation handles directory structure and session locking,
 * but actual data serialization will be added once NBT is implemented.
 */
class WorldSaveHandler {
public:
    // Constructor
    WorldSaveHandler(const std::string& worldName, MinecraftServer* server, DataFixer* dataFixer);

    // World save/load methods
    void saveWorld(LevelProperties* levelProperties, CompoundTag* compoundTag);
    void saveWorld(LevelProperties* levelProperties);
    bool saveChunks(const network::WorldSnapshot& snapshot, std::int64_t lastUpdate = 0);
    bool loadChunk(network::WorldSnapshot& snapshot, int chunkX, int chunkZ) const;
    bool loadOrGenerateChunks(network::WorldSnapshot& snapshot, std::int64_t worldSeed);
    bool loadOrGenerateChunks(network::WorldSnapshot& snapshot, std::int64_t worldSeed,
                              int centerChunkX, int centerChunkZ, int radius, bool circular,
                              const std::function<void(int, int, std::vector<std::uint16_t>,
                                                       std::vector<std::uint8_t>)>& onChunkLoaded = {});

    // Session lock methods
    void writeSessionLock();
    void checkSessionLock();

    // Properties read
    LevelProperties* readProperties();

    // Player data methods
    void savePlayerData(PlayerEntity* playerEntity);
    CompoundTag* loadPlayerData(PlayerEntity* playerEntity);
    std::vector<std::string> getSavedPlayerIds();

    // Accessors
    StructureManager* getStructureManager();
    DataFixer* getDataFixer();

private:
    std::string worldName_;
    std::int64_t saveStartTime_;
    StructureManager* structureManager_;
    DataFixer* dataFixer_;
};

} // namespace world
