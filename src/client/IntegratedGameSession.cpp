#include "client/IntegratedGameSession.h"

#include "client/IntegratedClient.h"
#include "network/InMemoryNetworkBridge.h"
#include "network/PacketRegistry.h"
#include "server/IntegratedServer.h"
#include "util/Logger.h"
#include "world/Dimension.h"

namespace client {

class IntegratedGameSession::State {
public:
    std::shared_ptr<::network::InMemoryNetworkBridge> bridge =
        std::make_shared<::network::InMemoryNetworkBridge>();
    std::shared_ptr<IntegratedClient> client = std::make_shared<IntegratedClient>();
    std::shared_ptr<::server::IntegratedServer> server = std::make_shared<::server::IntegratedServer>();
};

IntegratedGameSession::IntegratedGameSession() : state_(std::make_unique<State>()) {}
IntegratedGameSession::~IntegratedGameSession() {
    // Quiesce the bridge's server-dispatch thread while client and
    // server are both still fully alive; State's members would otherwise
    // be destroyed server-first while a queued C2S packet could still be
    // mid-dispatch into the dead IntegratedServer.
    state_->bridge->shutdown();
}

void IntegratedGameSession::start(
    std::int64_t worldSeed,
    std::function<const world::gen::BiomeDefinition&(int, int)> biomeLookup,
    std::shared_ptr<::world::WorldSaveHandler> saveHandler,
    std::string playerUuid, std::string gameMode, std::string levelName,
    int worldSpawnX, int worldSpawnY, int worldSpawnZ,
    double playerX, double playerY, double playerZ,
    float playerYaw, float playerPitch,
    const ::world::SavedPlayerPosition* savedPlayer,
    ::world::Dimension dimension, int difficulty,
    const ::world::SavedWorldMetadata* worldMeta) {
    ::network::initializePacketRegistry();
    // Java IntegratedServer boot lines (Server thread).
    ::util::Logger::info("Server", "Starting integrated minecraft server version 1.16.1");
    state_->server->initialize(worldSeed, std::move(biomeLookup));
    state_->server->configureAutosave(std::move(saveHandler), playerUuid,
        std::move(gameMode), std::move(levelName), worldSpawnX, worldSpawnY, worldSpawnZ,
        difficulty, worldMeta);
    state_->server->setSavedPlayer(playerUuid, playerX, playerY, playerZ,
                                   playerYaw, playerPitch, true, dimension);
    if (savedPlayer) state_->server->loadSavedInventory(*savedPlayer);
    state_->client->connectToNetwork(*state_->bridge);
    state_->server->connectToNetwork(*state_->bridge);
}

std::shared_ptr<IntegratedClient> IntegratedGameSession::getClient() const {
    return state_->client;
}

}