#include "world/level/storage/LevelStorage.h"
#include "nbt/NbtIo.h"

#include <algorithm>
#include <iostream>

namespace world {
namespace level {
namespace storage {

LevelStorage::LevelStorage(const std::filesystem::path& savesDirectory,
                           const std::filesystem::path& backupsDirectory, DataFixer* dataFixer)
    : savesDirectory_(savesDirectory), backupsDirectory_(backupsDirectory), dataFixer_(dataFixer) {
    std::error_code ec;
    std::filesystem::create_directories(savesDirectory_, ec);
}

std::vector<LevelSummary> LevelStorage::getLevelList() {
    std::vector<LevelSummary> list;
    std::error_code ec;
    if (!std::filesystem::is_directory(savesDirectory_, ec)) return list;

    for (const auto& entry : std::filesystem::directory_iterator(savesDirectory_, ec)) {
        if (ec || !entry.is_directory()) continue;
        const std::string name = entry.path().filename().string();
        std::unique_ptr<LevelProperties> owned;
        LevelProperties* levelProperties = getLevelProperties(name);
        if (levelProperties == nullptr) continue;
        if (levelProperties->getVersion() != 19132 && levelProperties->getVersion() != 19133) continue;

        LevelSummary summary;
        summary.name = name;
        summary.displayName = levelProperties->getLevelName();
        if (summary.displayName.empty()) summary.displayName = name;
        summary.lastPlayed = levelProperties->getLastPlayed();
        summary.gameMode = levelProperties->getGameMode();
        summary.hardcore = levelProperties->isHardcore();
        summary.commandsAllowed = levelProperties->areCommandsAllowed();
        summary.version = levelProperties->getVersion();
        list.push_back(summary);
        delete levelProperties;
    }

    std::sort(list.begin(), list.end(), [](const LevelSummary& a, const LevelSummary& b) {
        if (a.lastPlayed == b.lastPlayed) return a.name < b.name;
        return a.lastPlayed > b.lastPlayed;
    });
    return list;
}

WorldSaveHandler LevelStorage::createSaveHandler(const std::string& name, MinecraftServer* server) {
    return WorldSaveHandler(savesDirectory_, name, server, dataFixer_);
}

level::LevelProperties* LevelStorage::getLevelProperties(const std::string& name) {
    return getLevelProperties(savesDirectory_, dataFixer_, name);
}

level::LevelProperties* LevelStorage::getLevelProperties(const std::filesystem::path& savesDirectory,
                                                         DataFixer* /*dataFixer*/, const std::string& name) {
    const std::filesystem::path worldDir = savesDirectory / name;
    if (!std::filesystem::exists(worldDir)) return nullptr;

    auto tryRead = [](const std::filesystem::path& file) -> level::LevelProperties* {
        auto props = readLevelProperties(file);
        return props.release();
    };

    const std::filesystem::path levelDat = worldDir / "level.dat";
    if (std::filesystem::exists(levelDat)) {
        if (level::LevelProperties* props = tryRead(levelDat)) return props;
    }
    const std::filesystem::path levelDatOld = worldDir / "level.dat_old";
    if (std::filesystem::exists(levelDatOld)) {
        return tryRead(levelDatOld);
    }
    return nullptr;
}

std::unique_ptr<level::LevelProperties> LevelStorage::readLevelProperties(const std::filesystem::path& file) {
    try {
        nbt::CompoundTag compoundTag = nbt::NbtIo::readCompressed(file);
        const nbt::CompoundTag* data = compoundTag.getCompound("Data");
        if (data == nullptr) return nullptr;
        return std::make_unique<level::LevelProperties>(*data);
    } catch (const std::exception& ex) {
        std::cerr << "Exception reading " << file << ": " << ex.what() << std::endl;
        return nullptr;
    }
}

bool LevelStorage::levelExists(const std::string& name) const {
    return std::filesystem::is_directory(savesDirectory_ / name);
}

} // namespace storage
} // namespace level
} // namespace world
