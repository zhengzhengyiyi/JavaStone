#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

#include "world/Dimension.h"

namespace client { class IntegratedClient; }
namespace world::gen { struct BiomeDefinition; }
namespace world { class WorldSaveHandler; struct SavedPlayerPosition; struct SavedWorldMetadata; }

namespace client {

class IntegratedGameSession {
public:
    IntegratedGameSession();
    ~IntegratedGameSession();

    // worldSpawn* is the world's spawn point (persisted to level.dat);
    // player* is where this player actually enters the world.
    void start(std::int64_t worldSeed,
               std::function<const world::gen::BiomeDefinition&(int, int)> biomeLookup,
               std::shared_ptr<::world::WorldSaveHandler> saveHandler,
               std::string playerUuid, std::string gameMode, std::string levelName,
               int worldSpawnX, int worldSpawnY, int worldSpawnZ,
               double playerX, double playerY, double playerZ,
               float playerYaw = 0.0f, float playerPitch = 0.0f,
               const ::world::SavedPlayerPosition* savedPlayer = nullptr,
               ::world::Dimension dimension = ::world::Dimension::Overworld,
               int difficulty = 2,
               // level.dat metadata (time/weather/gamerules) restored into
               // the server's world state; nullptr = fresh defaults.
               const ::world::SavedWorldMetadata* worldMeta = nullptr);
    std::shared_ptr<IntegratedClient> getClient() const;

private:
    class State;
    std::unique_ptr<State> state_;
};

}