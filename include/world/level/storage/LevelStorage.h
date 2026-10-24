#pragma once

#include "world/GameMode.h"
#include "world/WorldSaveHandler.h"
#include "world/level/LevelProperties.h"

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

class DataFixer;
class MinecraftServer;

namespace world {
namespace level {
namespace storage {

struct LevelSummary {
    std::string name;
    std::string displayName;
    std::int64_t lastPlayed = 0;
    GameMode gameMode = GameMode::SURVIVAL;
    bool hardcore = false;
    bool commandsAllowed = false;
    int version = 0;
};

class LevelStorage {
public:
    LevelStorage(const std::filesystem::path& savesDirectory, const std::filesystem::path& backupsDirectory,
                 DataFixer* dataFixer);

    std::string getName() const { return "Anvil"; }
    std::vector<LevelSummary> getLevelList();

    WorldSaveHandler createSaveHandler(const std::string& name, MinecraftServer* server);
    level::LevelProperties* getLevelProperties(const std::string& name);
    static level::LevelProperties* getLevelProperties(const std::filesystem::path& savesDirectory, DataFixer* dataFixer,
                                                      const std::string& name);
    static std::unique_ptr<level::LevelProperties> readLevelProperties(const std::filesystem::path& file);

    bool levelExists(const std::string& name) const;
    const std::filesystem::path& getSavesDirectory() const { return savesDirectory_; }
    const std::filesystem::path& getBackupsDirectory() const { return backupsDirectory_; }

private:
    int getCurrentVersion() const { return 19133; }

    std::filesystem::path savesDirectory_;
    std::filesystem::path backupsDirectory_;
    DataFixer* dataFixer_;
};

} // namespace storage
} // namespace level
} // namespace world
