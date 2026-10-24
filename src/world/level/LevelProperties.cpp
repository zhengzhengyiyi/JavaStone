#include "world/level/LevelProperties.h"

#include <chrono>

namespace world {
namespace level {
namespace {

std::int64_t epochTimeMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::system_clock::now().time_since_epoch())
        .count();
}

}

LevelProperties::LevelProperties() = default;

LevelProperties::LevelProperties(const LevelInfo& levelInfo, const std::string& levelName) {
    loadLevelInfo(levelInfo);
    levelName_ = levelName;
    initialized_ = false;
}

LevelProperties::LevelProperties(const nbt::CompoundTag& compoundTag) {
    randomSeed_ = compoundTag.getLong("RandomSeed");
    if (compoundTag.contains("generatorName", nbt::TagType::String)) {
        generatorType_ = LevelGeneratorType::getTypeFromName(compoundTag.getString("generatorName"));
    }
    gameMode_ = byId(compoundTag.getInt("GameType"));
    structures_ = compoundTag.contains("MapFeatures") ? compoundTag.getBoolean("MapFeatures") : true;
    spawnX_ = compoundTag.getInt("SpawnX");
    spawnY_ = compoundTag.getInt("SpawnY");
    spawnZ_ = compoundTag.getInt("SpawnZ");
    time_ = compoundTag.getLong("Time");
    timeOfDay_ = compoundTag.contains("DayTime") ? compoundTag.getLong("DayTime") : time_;
    lastPlayed_ = compoundTag.getLong("LastPlayed");
    sizeOnDisk_ = compoundTag.getLong("SizeOnDisk");
    levelName_ = compoundTag.getString("LevelName");
    version_ = compoundTag.getInt("version");
    clearWeatherTime_ = compoundTag.getInt("clearWeatherTime");
    raining_ = compoundTag.getBoolean("raining");
    rainTime_ = compoundTag.getInt("rainTime");
    thundering_ = compoundTag.getBoolean("thundering");
    thunderTime_ = compoundTag.getInt("thunderTime");
    hardcore_ = compoundTag.getBoolean("hardcore");
    commandsAllowed_ = compoundTag.contains("allowCommands") ? compoundTag.getBoolean("allowCommands")
                                                             : (gameMode_ == GameMode::CREATIVE);
    initialized_ = compoundTag.getBoolean("initialized");

    if (const nbt::CompoundTag* version = compoundTag.getCompound("Version")) {
        versionName_ = version->getString("Name");
        versionId_ = version->getInt("Id");
        versionSnapshot_ = version->getBoolean("Snapshot");
    }
}

void LevelProperties::loadLevelInfo(const LevelInfo& levelInfo) {
    randomSeed_ = levelInfo.getSeed();
    gameMode_ = levelInfo.getGameMode();
    structures_ = levelInfo.hasStructures();
    hardcore_ = levelInfo.isHardcore();
    generatorType_ = levelInfo.getGeneratorType();
    commandsAllowed_ = levelInfo.allowCommands();
}

nbt::CompoundTag LevelProperties::cloneWorldTag(const nbt::CompoundTag* playerTag) const {
    nbt::CompoundTag compoundTag;
    updateProperties(compoundTag, playerTag);
    return compoundTag;
}

void LevelProperties::updateProperties(nbt::CompoundTag& levelTag, const nbt::CompoundTag* playerTag) const {
    nbt::CompoundTag versionTag;
    versionTag.putString("Name", versionName_);
    versionTag.putInt("Id", versionId_);
    versionTag.putBoolean("Snapshot", versionSnapshot_);
    levelTag.put("Version", std::move(versionTag));

    levelTag.putInt("DataVersion", versionId_);
    levelTag.putLong("RandomSeed", randomSeed_);
    levelTag.putString("generatorName", generatorType_ != nullptr ? generatorType_->getStoredName() : "default");
    levelTag.putInt("generatorVersion", generatorType_ != nullptr ? generatorType_->getVersion() : 1);
    levelTag.putInt("GameType", getId(gameMode_));
    levelTag.putBoolean("MapFeatures", structures_);
    levelTag.putInt("SpawnX", spawnX_);
    levelTag.putInt("SpawnY", spawnY_);
    levelTag.putInt("SpawnZ", spawnZ_);
    levelTag.putLong("Time", time_);
    levelTag.putLong("DayTime", timeOfDay_);
    levelTag.putLong("SizeOnDisk", sizeOnDisk_);
    levelTag.putLong("LastPlayed", epochTimeMs());
    levelTag.putString("LevelName", levelName_);
    levelTag.putInt("version", version_);
    levelTag.putInt("clearWeatherTime", clearWeatherTime_);
    levelTag.putInt("rainTime", rainTime_);
    levelTag.putBoolean("raining", raining_);
    levelTag.putInt("thunderTime", thunderTime_);
    levelTag.putBoolean("thundering", thundering_);
    levelTag.putBoolean("hardcore", hardcore_);
    levelTag.putBoolean("allowCommands", commandsAllowed_);
    levelTag.putBoolean("initialized", initialized_);
    levelTag.putDouble("BorderCenterX", 0.0);
    levelTag.putDouble("BorderCenterZ", 0.0);
    levelTag.putDouble("BorderSize", 6.0E7);
    levelTag.putLong("BorderSizeLerpTime", 0);
    levelTag.putDouble("BorderSafeZone", 5.0);
    levelTag.putDouble("BorderDamagePerBlock", 0.2);
    levelTag.putDouble("BorderSizeLerpTarget", 0.0);
    levelTag.putDouble("BorderWarningBlocks", 5.0);
    levelTag.putDouble("BorderWarningTime", 15.0);
    levelTag.putByte("Difficulty", 2);
    levelTag.putBoolean("DifficultyLocked", false);

    if (playerTag != nullptr) {
        levelTag.put("Player", *playerTag);
    }
}

} // namespace level
} // namespace world
