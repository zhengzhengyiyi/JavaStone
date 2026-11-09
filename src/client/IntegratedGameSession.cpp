#include "client/IntegratedGameSession.h"

#include "client/IntegratedClient.h"
#include "network/InMemoryNetworkBridge.h"
#include "network/PacketRegistry.h"
#include "server/IntegratedServer.h"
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
IntegratedGameSession::~IntegratedGameSession() = default;

void IntegratedGameSession::start(
    std::int64_t worldSeed,
    std::function<const world::gen::BiomeDefinition&(int, int)> biomeLookup,
    std::shared_ptr<::world::WorldSaveHandler> saveHandler,
    std::string playerUuid, std::string gameMode, std::string levelName,
    int worldSpawnX, int worldSpawnY, int worldSpawnZ,
    double playerX, double playerY, double playerZ,
    float playerYaw, float playerPitch,
    const ::world::SavedPlayerPosition* savedPlayer,
    ::world::Dimension dimension) {
    ::network::initializePacketRegistry();
    state_->server->initialize(worldSeed, std::move(biomeLookup));
    state_->server->configureAutosave(std::move(saveHandler), playerUuid,
        std::move(gameMode), std::move(levelName), worldSpawnX, worldSpawnY, worldSpawnZ);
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