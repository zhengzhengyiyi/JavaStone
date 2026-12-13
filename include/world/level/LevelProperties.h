#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "world/WorldGenSettings.h"
#include "world/level/LevelInfo.h"

namespace world::level {

// Java net.minecraft.world.border.WorldBorder.Properties — the six
// world-border values persisted in level.dat (BorderCenterX/Z, BorderSize,
// BorderSizeLerpTime/Target, BorderSafeZone, BorderDamagePerBlock,
// BorderWarningBlocks/Time).
struct WorldBorderProperties {
    double centerX = 0.0;
    double centerZ = 0.0;
    double size = 5.9999968e7;   // WorldBorder.DEFAULT_BORDER
    std::int64_t sizeLerpTime = 0;
    double sizeLerpTarget = 5.9999968e7;
    double safeZone = 5.0;
    double damagePerBlock = 0.2;
    double warningBlocks = 5.0;
    double warningTime = 15.0;
};

// Java net.minecraft.world.level.LevelProperties — the mutable world
// properties persisted as the "Data" compound of level.dat. WorldSaveHandler
// owns the NBT codec; this class is the in-memory model (Java's
// ServerWorldProperties + SaveProperties surface).
class LevelProperties {
public:
    // Java's no-arg ctor seeds the same defaults level.dat starts with.
    LevelProperties();

    // ---- LevelInfo (creation options) ----
    const LevelInfo& levelInfo() const { return levelInfo_; }
    LevelInfo& levelInfo() { return levelInfo_; }
    void setGameMode(int gameMode) { levelInfo_ = levelInfo_.withGameMode(gameMode); }
    void setDifficulty(int difficulty) { levelInfo_ = levelInfo_.withDifficulty(difficulty); }
    void setLevelName(const std::string& name) { levelInfo_.levelName = name; }
    void setGameRules(std::map<std::string, std::string> rules) {
        levelInfo_ = levelInfo_.withGameRules(std::move(rules));
    }
    std::string getLevelName() const { return levelInfo_.levelName; }
    int getGameMode() const { return levelInfo_.gameMode; }
    bool isHardcore() const { return levelInfo_.hardcore; }
    bool areCommandsAllowed() const { return levelInfo_.allowCommands; }
    int getDifficulty() const { return levelInfo_.difficulty; }
    bool hasStructures() const { return levelInfo_.structures; }

    // ---- Generator options (Java GeneratorOptions fields) ----
    std::int64_t seed = 0;
    ::world::WorldGeneratorType generatorType = ::world::WorldGeneratorType::Default;
    int generatorVersion = 1;
    ::world::FlatWorldOptions flatOptions;
    ::world::BuffetWorldOptions buffetOptions;
    bool bonusChest = false;

    // ---- Spawn / world state ----
    int spawnX = 0;
    int spawnY = 0;
    int spawnZ = 0;
    void setSpawnPos(int x, int y, int z) { spawnX = x; spawnY = y; spawnZ = z; }
    int getSpawnX() const { return spawnX; }
    int getSpawnY() const { return spawnY; }
    int getSpawnZ() const { return spawnZ; }

    std::int64_t time = 0;        // world age (Time)
    std::int64_t timeOfDay = 0;   // day time (DayTime)
    void setTime(std::int64_t value) { time = value; }
    void setTimeOfDay(std::int64_t value) { timeOfDay = value; }
    std::int64_t getTime() const { return time; }
    std::int64_t getTimeOfDay() const { return timeOfDay; }

    int dataVersion = -1;         // DataVersion (shared constants world version)
    int version = 19133;          // level format version

    // ---- Weather ----
    int clearWeatherTime = 0;
    int rainTime = 0;
    bool raining = false;
    int thunderTime = 0;
    bool thundering = false;
    void setClearWeatherTime(int value) { clearWeatherTime = value; }
    void setRainTime(int value) { rainTime = value; }
    void setRaining(bool value) { raining = value; }
    void setThunderTime(int value) { thunderTime = value; }
    void setThundering(bool value) { thundering = value; }

    bool initialized = false;
    void setInitialized(bool value) { initialized = value; }
    bool isInitialized() const { return initialized; }
    bool difficultyLocked = false;
    void setDifficultyLocked(bool value) { difficultyLocked = value; }

    // ---- World border ----
    WorldBorderProperties worldBorder;
    const WorldBorderProperties& getWorldBorder() const { return worldBorder; }
    void setWorldBorder(const WorldBorderProperties& value) { worldBorder = value; }

    // ---- Wandering trader ----
    int wanderingTraderSpawnDelay = 0;
    int wanderingTraderSpawnChance = 0;
    void setWanderingTraderSpawnDelay(int value) { wanderingTraderSpawnDelay = value; }
    void setWanderingTraderSpawnChance(int value) { wanderingTraderSpawnChance = value; }

    // ---- Server metadata ----
    std::vector<std::string> serverBrands{"vanilla"};
    bool modded = false;
    void addServerBrand(const std::string& brand, bool isModded);

    // ---- Data packs (inside LevelInfo) ----
    const std::vector<std::string>& enabledDataPacks() const { return levelInfo_.enabledDataPacks; }
    const std::vector<std::string>& disabledDataPacks() const { return levelInfo_.disabledDataPacks; }

private:
    LevelInfo levelInfo_;
};

} // namespace world::level
