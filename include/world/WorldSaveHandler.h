#pragma once

#include "world/level/LevelProperties.h"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

class DataFixer;
class PlayerEntity;
class MinecraftServer;
class StructureManager;

namespace nbt {
class CompoundTag;
}

namespace world {

/**
 * WorldSaveHandler handles saving and loading world data.
 * This mirrors the Java WorldSaveHandler class from Minecraft.
 */
class WorldSaveHandler {
public:
    WorldSaveHandler(const std::filesystem::path& worldsDirectory, const std::string& worldName,
                     MinecraftServer* server, DataFixer* dataFixer);
    ~WorldSaveHandler();

    WorldSaveHandler(const WorldSaveHandler&) = delete;
    WorldSaveHandler& operator=(const WorldSaveHandler&) = delete;
    WorldSaveHandler(WorldSaveHandler&& other) noexcept;
    WorldSaveHandler& operator=(WorldSaveHandler&& other) noexcept;

    void saveWorld(level::LevelProperties* levelProperties, const nbt::CompoundTag* compoundTag);
    void saveWorld(level::LevelProperties* levelProperties);

    void writeSessionLock();
    void checkSessionLock();

    level::LevelProperties* readProperties();

    void savePlayerData(PlayerEntity* playerEntity);
    nbt::CompoundTag* loadPlayerData(PlayerEntity* playerEntity);
    std::vector<std::string> getSavedPlayerIds();

    StructureManager* getStructureManager();
    DataFixer* getDataFixer();
    const std::filesystem::path& getWorldDir() const { return worldDir_; }
    const std::string& getWorldName() const { return worldName_; }

private:
    std::filesystem::path worldDir_;
    std::filesystem::path playerDataDir_;
    std::string worldName_;
    std::int64_t saveStartTime_;
    StructureManager* structureManager_;
    DataFixer* dataFixer_;
    level::LevelProperties* cachedProperties_ = nullptr;
};

} // namespace world
