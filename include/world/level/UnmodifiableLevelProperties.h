#pragma once

#include "world/level/LevelProperties.h"

namespace world::level {

// Java net.minecraft.world.level.UnmodifiableLevelProperties — the
// read-only ServerWorldProperties view handed to dimensions that must not
// mutate world state. In C++ this is a const-correctness wrapper: it exposes
// only getters over a LevelProperties (or any ServerWorldProperties-like
// source) and no mutators.
class UnmodifiableLevelProperties {
public:
    explicit UnmodifiableLevelProperties(const LevelProperties& properties)
        : properties_(properties) {}

    int getSpawnX() const { return properties_.getSpawnX(); }
    int getSpawnY() const { return properties_.getSpawnY(); }
    int getSpawnZ() const { return properties_.getSpawnZ(); }
    std::int64_t getTime() const { return properties_.getTime(); }
    std::int64_t getTimeOfDay() const { return properties_.getTimeOfDay(); }
    std::string getLevelName() const { return properties_.getLevelName(); }
    int getClearWeatherTime() const { return properties_.clearWeatherTime; }
    bool isThundering() const { return properties_.thundering; }
    int getThunderTime() const { return properties_.thunderTime; }
    bool isRaining() const { return properties_.raining; }
    int getRainTime() const { return properties_.rainTime; }
    int getGameMode() const { return properties_.getGameMode(); }
    bool isHardcore() const { return properties_.isHardcore(); }
    bool areCommandsAllowed() const { return properties_.areCommandsAllowed(); }
    bool isInitialized() const { return properties_.isInitialized(); }
    int getDifficulty() const { return properties_.getDifficulty(); }
    bool isDifficultyLocked() const { return properties_.difficultyLocked; }
    const WorldBorderProperties& getWorldBorder() const { return properties_.getWorldBorder(); }
    int getWanderingTraderSpawnDelay() const { return properties_.wanderingTraderSpawnDelay; }
    int getWanderingTraderSpawnChance() const { return properties_.wanderingTraderSpawnChance; }
    const LevelInfo& levelInfo() const { return properties_.levelInfo(); }

private:
    const LevelProperties& properties_;
};

} // namespace world::level
