#pragma once

#include "world/GameMode.h"
#include "world/level/LevelGeneratorType.h"

#include <cstdint>

namespace world {
namespace level {

class LevelProperties;

class LevelInfo {
public:
    LevelInfo(std::int64_t seed, GameMode gameMode, bool structures, bool hardcore, LevelGeneratorType* generatorType);
    explicit LevelInfo(const LevelProperties& levelProperties);

    LevelInfo& setBonusChest();
    LevelInfo& enableCommands();

    bool hasBonusChest() const { return bonusChest_; }
    std::int64_t getSeed() const { return seed_; }
    GameMode getGameMode() const { return gameMode_; }
    bool isHardcore() const { return hardcore_; }
    bool hasStructures() const { return structures_; }
    LevelGeneratorType* getGeneratorType() const { return generatorType_; }
    bool allowCommands() const { return commands_; }

private:
    std::int64_t seed_;
    GameMode gameMode_;
    bool structures_;
    bool hardcore_;
    LevelGeneratorType* generatorType_;
    bool commands_ = false;
    bool bonusChest_ = false;
};

} // namespace level
} // namespace world
