#pragma once

#include "nbt/CompoundTag.h"
#include "world/GameMode.h"
#include "world/level/LevelGeneratorType.h"
#include "world/level/LevelInfo.h"

#include <cstdint>
#include <string>

namespace world {
namespace level {

class LevelProperties {
public:
    LevelProperties();
    LevelProperties(const LevelInfo& levelInfo, const std::string& levelName);
    explicit LevelProperties(const nbt::CompoundTag& compoundTag);

    void loadLevelInfo(const LevelInfo& levelInfo);
    nbt::CompoundTag cloneWorldTag(const nbt::CompoundTag* playerTag = nullptr) const;

    void setVersion(int version) { version_ = version; }
    int getVersion() const { return version_; }

    std::int64_t getSeed() const { return randomSeed_; }
    void setSeed(std::int64_t seed) { randomSeed_ = seed; }

    std::string getLevelName() const { return levelName_; }
    void setLevelName(const std::string& levelName) { levelName_ = levelName; }

    GameMode getGameMode() const { return gameMode_; }
    void setGameMode(GameMode gameMode) { gameMode_ = gameMode; }

    bool isHardcore() const { return hardcore_; }
    bool areCommandsAllowed() const { return commandsAllowed_; }
    bool hasStructures() const { return structures_; }
    LevelGeneratorType* getGeneratorType() const { return generatorType_; }

    std::int64_t getLastPlayed() const { return lastPlayed_; }
    void setLastPlayed(std::int64_t lastPlayed) { lastPlayed_ = lastPlayed; }

    int getSpawnX() const { return spawnX_; }
    int getSpawnY() const { return spawnY_; }
    int getSpawnZ() const { return spawnZ_; }
    void setSpawnX(int x) { spawnX_ = x; }
    void setSpawnY(int y) { spawnY_ = y; }
    void setSpawnZ(int z) { spawnZ_ = z; }

    std::string getVersionName() const { return versionName_; }
    int getVersionId() const { return versionId_; }
    bool isVersionSnapshot() const { return versionSnapshot_; }

private:
    void updateProperties(nbt::CompoundTag& levelTag, const nbt::CompoundTag* playerTag) const;

    std::string versionName_ = "1.14.4";
    int versionId_ = 1976;
    bool versionSnapshot_ = false;
    std::int64_t randomSeed_ = 0;
    LevelGeneratorType* generatorType_ = &LevelGeneratorType::DEFAULT;
    int spawnX_ = 0;
    int spawnY_ = 64;
    int spawnZ_ = 0;
    std::int64_t time_ = 0;
    std::int64_t timeOfDay_ = 0;
    std::int64_t lastPlayed_ = 0;
    std::int64_t sizeOnDisk_ = 0;
    std::string levelName_;
    int version_ = 19133;
    int clearWeatherTime_ = 0;
    bool raining_ = false;
    int rainTime_ = 0;
    bool thundering_ = false;
    int thunderTime_ = 0;
    GameMode gameMode_ = GameMode::SURVIVAL;
    bool structures_ = true;
    bool hardcore_ = false;
    bool commandsAllowed_ = false;
    bool initialized_ = false;
};

} // namespace level
} // namespace world
