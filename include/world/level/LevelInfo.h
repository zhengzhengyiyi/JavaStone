#pragma once

#include <map>
#include <string>
#include <vector>

namespace world::level {

// Java net.minecraft.world.level.LevelInfo — the world-creation options
// stored inside level.dat: display name, game mode, MapFeatures
// (generate structures), difficulty, hardcore, allowCommands, the gamerule
// snapshot and the data pack selection. The withX methods mirror Java's
// method_28382/28381/28385/29557 copies.
struct LevelInfo {
    std::string levelName;
    // GameMode id: 0 survival, 1 creative, 2 adventure, 3 spectator.
    int gameMode = 0;
    bool structures = true;    // level.dat MapFeatures
    int difficulty = 2;        // 0 peaceful, 1 easy, 2 normal, 3 hard
    bool hardcore = false;
    bool allowCommands = false;
    // Java GameRules serialized to NBT as name -> string value. An empty
    // map means "all rules at their registered defaults".
    std::map<std::string, std::string> gameRules;
    // Java DataPackSettings: enabled/disabled pack id lists.
    std::vector<std::string> enabledDataPacks{"vanilla"};
    std::vector<std::string> disabledDataPacks;

    LevelInfo withGameMode(int mode) const;
    LevelInfo withDifficulty(int value) const;
    LevelInfo withGameRules(std::map<std::string, std::string> rules) const;
    LevelInfo withDataPackSettings(std::vector<std::string> enabled,
                                   std::vector<std::string> disabled) const;
    // Java method_28385 — the copy handed to clients (fresh GameRules).
    LevelInfo copyForClient() const;
};

} // namespace world::level
