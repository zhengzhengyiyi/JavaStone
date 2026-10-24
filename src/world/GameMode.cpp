#include "world/GameMode.h"

namespace world {

int getId(GameMode gameMode) {
    return static_cast<int>(gameMode);
}

const char* getName(GameMode gameMode) {
    switch (gameMode) {
        case GameMode::SURVIVAL: return "survival";
        case GameMode::CREATIVE: return "creative";
        case GameMode::ADVENTURE: return "adventure";
        case GameMode::SPECTATOR: return "spectator";
        default: return "";
    }
}

GameMode byId(int id) {
    return byId(id, GameMode::SURVIVAL);
}

GameMode byId(int id, GameMode defaultMode) {
    switch (id) {
        case 0: return GameMode::SURVIVAL;
        case 1: return GameMode::CREATIVE;
        case 2: return GameMode::ADVENTURE;
        case 3: return GameMode::SPECTATOR;
        case -1: return GameMode::NOT_SET;
        default: return defaultMode;
    }
}

GameMode byName(const std::string& name) {
    if (name == "creative") return GameMode::CREATIVE;
    if (name == "adventure") return GameMode::ADVENTURE;
    if (name == "spectator") return GameMode::SPECTATOR;
    if (name == "survival") return GameMode::SURVIVAL;
    return GameMode::SURVIVAL;
}

} // namespace world
