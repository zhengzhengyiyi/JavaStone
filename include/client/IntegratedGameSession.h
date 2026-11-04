#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace client { class IntegratedClient; }
namespace world::gen { struct BiomeDefinition; }
namespace world { class WorldSaveHandler; }

namespace client {

class IntegratedGameSession {
public:
    IntegratedGameSession();
    ~IntegratedGameSession();

    void start(std::int64_t worldSeed,
               std::function<const world::gen::BiomeDefinition&(int, int)> biomeLookup,
               std::shared_ptr<::world::WorldSaveHandler> saveHandler,
               std::string playerUuid, std::string gameMode, std::string levelName,
               int spawnX, int spawnY, int spawnZ);
    std::shared_ptr<IntegratedClient> getClient() const;

private:
    class State;
    std::unique_ptr<State> state_;
};

}