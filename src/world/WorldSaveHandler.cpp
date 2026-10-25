#include "world/WorldSaveHandler.h"

#include <chrono>
#include <fstream>
#include <filesystem>
#include <iostream>

// Placeholder forward declarations for missing types
class DataFixer;
class PlayerEntity;
class CompoundTag;
class MinecraftServer;
class StructureManager;
class LevelProperties;

namespace world {

// Constructor
WorldSaveHandler::WorldSaveHandler(const std::string& worldName,
                                  MinecraftServer* server, DataFixer* dataFixer)
    : worldName_(worldName)
    , saveStartTime_(std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count())
    , structureManager_(nullptr)
    , dataFixer_(dataFixer) {
    // Create world directory (worldName_ is the full path)
    std::filesystem::path worldDir(worldName_);
    std::filesystem::create_directories(worldDir);

    std::cout << "WorldSaveHandler: Created directory: " << worldDir.string() << std::endl;

    // Create playerdata directory if server is provided
    if (server != nullptr) {
        std::filesystem::path playerDataDir = worldDir / "playerdata";
        std::filesystem::create_directories(playerDataDir);
        // StructureManager would be created here if implemented
        // this.structureManager = new StructureManager(server, this.worldDir, dataFixer);
    }

    // Write session lock to prevent concurrent access
    writeSessionLock();
}

// World save/load methods
void WorldSaveHandler::saveWorld(LevelProperties* levelProperties, CompoundTag* compoundTag) {
    // TODO: Requires NBT (Named Binary Tag) implementation
    // Java reference:
    // levelProperties.setVersion(19133);
    // CompoundTag compoundTag2 = levelProperties.cloneWorldTag(compoundTag);
    // CompoundTag compoundTag3 = new CompoundTag();
    // compoundTag3.put("Data", compoundTag2);
    // Write to level.dat_new, rename to level.dat, etc.

    std::filesystem::path worldDir(worldName_);
    std::filesystem::path levelDatNew = worldDir / "level.dat_new";
    std::filesystem::path levelDatOld = worldDir / "level.dat_old";
    std::filesystem::path levelDat = worldDir / "level.dat";

    // For now, just create empty level.dat to indicate world exists
    // Once NBT is implemented, this should write actual level data
    std::ofstream file(levelDatNew, std::ios::binary);
    if (file.is_open()) {
        // Placeholder: write minimal marker
        const char marker[] = "JAVASTONE_LEVEL";
        file.write(marker, sizeof(marker));
        file.close();

        // Atomic rename pattern from Java
        if (std::filesystem::exists(levelDatOld)) {
            std::filesystem::remove(levelDatOld);
        }
        if (std::filesystem::exists(levelDat)) {
            std::filesystem::rename(levelDat, levelDatOld);
        }
        std::filesystem::rename(levelDatNew, levelDat);
        if (std::filesystem::exists(levelDatNew)) {
            std::filesystem::remove(levelDatNew);
        }
    }
}

void WorldSaveHandler::saveWorld(LevelProperties* levelProperties) {
    saveWorld(levelProperties, nullptr);
}

// Session lock methods
void WorldSaveHandler::writeSessionLock() {
    std::filesystem::path worldDir(worldName_);
    std::filesystem::path sessionLock = worldDir / "session.lock";

    std::ofstream file(sessionLock, std::ios::binary);
    if (file.is_open()) {
        file.write(reinterpret_cast<const char*>(&saveStartTime_), sizeof(saveStartTime_));
        file.close();
    } else {
        std::cerr << "Failed to write session lock for world: " << worldName_ << std::endl;
    }
}

void WorldSaveHandler::checkSessionLock() {
    std::filesystem::path worldDir(worldName_);
    std::filesystem::path sessionLock = worldDir / "session.lock";

    if (!std::filesystem::exists(sessionLock)) {
        std::cerr << "Session lock file not found for world: " << worldName_ << std::endl;
        return;
    }

    std::ifstream file(sessionLock, std::ios::binary);
    if (file.is_open()) {
        std::int64_t savedTime;
        file.read(reinterpret_cast<char*>(&savedTime), sizeof(savedTime));
        file.close();

        if (savedTime != saveStartTime_) {
            std::cerr << "Session lock mismatch for world: " << worldName_
                      << " (saved: " << savedTime << ", current: " << saveStartTime_ << ")" << std::endl;
            // In Java, this throws SessionLockException
        }
    } else {
        std::cerr << "Failed to read session lock for world: " << worldName_ << std::endl;
    }
}

// Properties read
LevelProperties* WorldSaveHandler::readProperties() {
    // TODO: Requires NBT implementation
    // Java reference:
    // Try to read level.dat, fallback to level.dat_old
    // return LevelStorage.readLevelProperties(file, this.dataFixer);

    std::filesystem::path worldDir(worldName_);
    std::filesystem::path levelDat = worldDir / "level.dat";

    if (std::filesystem::exists(levelDat)) {
        // Once NBT is implemented, parse and return LevelProperties
        return nullptr;
    }

    std::filesystem::path levelDatOld = worldDir / "level.dat_old";
    if (std::filesystem::exists(levelDatOld)) {
        // Once NBT is implemented, parse and return LevelProperties
        return nullptr;
    }

    return nullptr;
}

// Player data methods
void WorldSaveHandler::savePlayerData(PlayerEntity* playerEntity) {
    // TODO: Requires NBT implementation and PlayerEntity::toTag()
    // Java reference:
    // CompoundTag compoundTag = playerEntity.toTag(new CompoundTag());
    // File file = new File(this.playerDataDir, playerEntity.getUuidAsString() + ".dat.tmp");
    // File file2 = new File(this.playerDataDir, playerEntity.getUuidAsString() + ".dat");
    // NbtIo.writeCompressed(compoundTag, new FileOutputStream(file));
    // Atomic rename pattern

    std::filesystem::path worldDir(worldName_);
    std::filesystem::path playerDataDir = worldDir / "playerdata";
    std::filesystem::create_directories(playerDataDir);

    // Placeholder: create empty player data file
    std::ofstream file(playerDataDir / "player.dat.tmp");
    if (file.is_open()) {
        file.close();
        std::filesystem::rename(playerDataDir / "player.dat.tmp",
                                playerDataDir / "player.dat");
    }
}

CompoundTag* WorldSaveHandler::loadPlayerData(PlayerEntity* playerEntity) {
    // TODO: Requires NBT implementation and PlayerEntity::fromTag()
    // Java reference:
    // Read from playerdata/uuid.dat
    // Apply data fixer if needed

    return nullptr;
}

std::vector<std::string> WorldSaveHandler::getSavedPlayerIds() {
    std::vector<std::string> playerIds;

    std::filesystem::path worldDir(worldName_);
    std::filesystem::path playerDataDir = worldDir / "playerdata";

    if (!std::filesystem::exists(playerDataDir)) {
        return playerIds;
    }

    for (const auto& entry : std::filesystem::directory_iterator(playerDataDir)) {
        if (entry.path().extension() == ".dat") {
            std::string filename = entry.path().stem().string();
            playerIds.push_back(filename);
        }
    }

    return playerIds;
}

// Accessors
StructureManager* WorldSaveHandler::getStructureManager() {
    return structureManager_;
}

DataFixer* WorldSaveHandler::getDataFixer() {
    return dataFixer_;
}

} // namespace world
