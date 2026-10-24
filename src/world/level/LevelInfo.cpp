#include "world/level/LevelInfo.h"
#include "world/level/LevelProperties.h"

namespace world {
namespace level {

LevelInfo::LevelInfo(std::int64_t seed, GameMode gameMode, bool structures, bool hardcore, LevelGeneratorType* generatorType)
    : seed_(seed)
    , gameMode_(gameMode)
    , structures_(structures)
    , hardcore_(hardcore)
    , generatorType_(generatorType != nullptr ? generatorType : &LevelGeneratorType::DEFAULT) {}

LevelInfo::LevelInfo(const LevelProperties& levelProperties)
    : LevelInfo(levelProperties.getSeed(), levelProperties.getGameMode(), levelProperties.hasStructures(),
                levelProperties.isHardcore(), levelProperties.getGeneratorType()) {}

LevelInfo& LevelInfo::setBonusChest() {
    bonusChest_ = true;
    return *this;
}

LevelInfo& LevelInfo::enableCommands() {
    commands_ = true;
    return *this;
}

} // namespace level
} // namespace world
