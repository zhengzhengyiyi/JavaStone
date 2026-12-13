#include "world/level/LevelInfo.h"

namespace world::level {

LevelInfo LevelInfo::withGameMode(int mode) const {
    LevelInfo copy = *this;
    copy.gameMode = mode;
    return copy;
}

LevelInfo LevelInfo::withDifficulty(int value) const {
    LevelInfo copy = *this;
    copy.difficulty = value;
    return copy;
}

LevelInfo LevelInfo::withGameRules(std::map<std::string, std::string> rules) const {
    LevelInfo copy = *this;
    copy.gameRules = std::move(rules);
    return copy;
}

LevelInfo LevelInfo::withDataPackSettings(std::vector<std::string> enabled,
                                          std::vector<std::string> disabled) const {
    LevelInfo copy = *this;
    copy.enabledDataPacks = std::move(enabled);
    copy.disabledDataPacks = std::move(disabled);
    return copy;
}

LevelInfo LevelInfo::copyForClient() const {
    // Java method_28385 returns a copy with a fresh GameRules object — the
    // map copy gives the same isolation.
    return *this;
}

} // namespace world::level
