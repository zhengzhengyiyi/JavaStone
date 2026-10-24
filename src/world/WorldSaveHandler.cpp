#include "world/WorldSaveHandler.h"
#include "nbt/NbtIo.h"

#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

class DataFixer;
class PlayerEntity;
class MinecraftServer;
class StructureManager;

namespace world {
namespace {

std::int64_t measuringTimeMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

}

WorldSaveHandler::WorldSaveHandler(const std::filesystem::path& worldsDirectory, const std::string& worldName,
                                   MinecraftServer* server, DataFixer* dataFixer)
    : worldDir_(worldsDirectory / worldName)
    , playerDataDir_(worldDir_ / "playerdata")
    , worldName_(worldName)
    , saveStartTime_(measuringTimeMs())
    , structureManager_(nullptr)
    , dataFixer_(dataFixer) {
    std::error_code ec;
    std::filesystem::create_directories(worldDir_, ec);
    if (server != nullptr) {
        std::filesystem::create_directories(playerDataDir_, ec);
    }
    writeSessionLock();
}

WorldSaveHandler::~WorldSaveHandler() {
    delete cachedProperties_;
    cachedProperties_ = nullptr;
}

WorldSaveHandler::WorldSaveHandler(WorldSaveHandler&& other) noexcept
    : worldDir_(std::move(other.worldDir_))
    , playerDataDir_(std::move(other.playerDataDir_))
    , worldName_(std::move(other.worldName_))
    , saveStartTime_(other.saveStartTime_)
    , structureManager_(other.structureManager_)
    , dataFixer_(other.dataFixer_)
    , cachedProperties_(other.cachedProperties_) {
    other.structureManager_ = nullptr;
    other.dataFixer_ = nullptr;
    other.cachedProperties_ = nullptr;
}

WorldSaveHandler& WorldSaveHandler::operator=(WorldSaveHandler&& other) noexcept {
    if (this != &other) {
        delete cachedProperties_;
        worldDir_ = std::move(other.worldDir_);
        playerDataDir_ = std::move(other.playerDataDir_);
        worldName_ = std::move(other.worldName_);
        saveStartTime_ = other.saveStartTime_;
        structureManager_ = other.structureManager_;
        dataFixer_ = other.dataFixer_;
        cachedProperties_ = other.cachedProperties_;
        other.structureManager_ = nullptr;
        other.dataFixer_ = nullptr;
        other.cachedProperties_ = nullptr;
    }
    return *this;
}

void WorldSaveHandler::saveWorld(level::LevelProperties* levelProperties, const nbt::CompoundTag* compoundTag) {
    if (levelProperties == nullptr) return;
    levelProperties->setVersion(19133);

    nbt::CompoundTag dataTag = levelProperties->cloneWorldTag(compoundTag);
    nbt::CompoundTag root;
    root.put("Data", std::move(dataTag));

    const std::filesystem::path fileNew = worldDir_ / "level.dat_new";
    const std::filesystem::path fileOld = worldDir_ / "level.dat_old";
    const std::filesystem::path file = worldDir_ / "level.dat";

    try {
        nbt::NbtIo::writeCompressed(root, fileNew);
        std::error_code ec;
        if (std::filesystem::exists(fileOld, ec)) {
            std::filesystem::remove(fileOld, ec);
        }
        if (std::filesystem::exists(file, ec)) {
            std::filesystem::rename(file, fileOld, ec);
        }
        if (std::filesystem::exists(file, ec)) {
            std::filesystem::remove(file, ec);
        }
        std::filesystem::rename(fileNew, file, ec);
        if (std::filesystem::exists(fileNew, ec)) {
            std::filesystem::remove(fileNew, ec);
        }
    } catch (const std::exception& ex) {
        std::cerr << "Failed to save world: " << ex.what() << std::endl;
    }
}

void WorldSaveHandler::saveWorld(level::LevelProperties* levelProperties) {
    saveWorld(levelProperties, nullptr);
}

void WorldSaveHandler::writeSessionLock() {
    try {
        std::ofstream out(worldDir_ / "session.lock", std::ios::binary);
        const std::uint64_t value = static_cast<std::uint64_t>(saveStartTime_);
        for (int shift = 56; shift >= 0; shift -= 8) {
            const char byte = static_cast<char>((value >> shift) & 0xFF);
            out.put(byte);
        }
    } catch (...) {
        throw std::runtime_error("Failed to check session lock, aborting");
    }
}

void WorldSaveHandler::checkSessionLock() {
    std::ifstream in(worldDir_ / "session.lock", std::ios::binary);
    if (!in) throw std::runtime_error("Failed to check session lock, aborting");
    std::uint64_t value = 0;
    for (int i = 0; i < 8; ++i) {
        const int byte = in.get();
        if (byte < 0) throw std::runtime_error("Failed to check session lock, aborting");
        value = (value << 8) | static_cast<std::uint8_t>(byte);
    }
    if (static_cast<std::int64_t>(value) != saveStartTime_) {
        throw std::runtime_error("The save is being accessed from another location, aborting");
    }
}

level::LevelProperties* WorldSaveHandler::readProperties() {
    delete cachedProperties_;
    cachedProperties_ = nullptr;

    try {
        const std::filesystem::path levelDat = worldDir_ / "level.dat";
        if (std::filesystem::exists(levelDat)) {
            nbt::CompoundTag root = nbt::NbtIo::readCompressed(levelDat);
            if (const nbt::CompoundTag* data = root.getCompound("Data")) {
                cachedProperties_ = new level::LevelProperties(*data);
                return cachedProperties_;
            }
        }
        const std::filesystem::path levelDatOld = worldDir_ / "level.dat_old";
        if (std::filesystem::exists(levelDatOld)) {
            nbt::CompoundTag root = nbt::NbtIo::readCompressed(levelDatOld);
            if (const nbt::CompoundTag* data = root.getCompound("Data")) {
                cachedProperties_ = new level::LevelProperties(*data);
                return cachedProperties_;
            }
        }
    } catch (const std::exception& ex) {
        std::cerr << "Exception reading level properties: " << ex.what() << std::endl;
    }
    return nullptr;
}

void WorldSaveHandler::savePlayerData(PlayerEntity* /*playerEntity*/) {}

nbt::CompoundTag* WorldSaveHandler::loadPlayerData(PlayerEntity* /*playerEntity*/) {
    return nullptr;
}

std::vector<std::string> WorldSaveHandler::getSavedPlayerIds() {
    return {};
}

StructureManager* WorldSaveHandler::getStructureManager() {
    return structureManager_;
}

DataFixer* WorldSaveHandler::getDataFixer() {
    return dataFixer_;
}

} // namespace world
