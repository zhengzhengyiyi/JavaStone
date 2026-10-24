#pragma once

#include <string>

namespace world {

enum class GameMode {
    NOT_SET = -1,
    SURVIVAL = 0,
    CREATIVE = 1,
    ADVENTURE = 2,
    SPECTATOR = 3
};

int getId(GameMode gameMode);
const char* getName(GameMode gameMode);
GameMode byId(int id);
GameMode byId(int id, GameMode defaultMode);
GameMode byName(const std::string& name);

} // namespace world
