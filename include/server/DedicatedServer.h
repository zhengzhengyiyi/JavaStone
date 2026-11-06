#pragma once

#include "network/NetworkState.h"
#include "network/ServerConnection.h"
#include "server/IntegratedServer.h"
#include "world/gen/BiomeRegistry.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <string>

namespace world { class WorldSaveHandler; }

namespace server {

/**
 * Headless dedicated server. Hosts a world over real TCP sockets so that
 * another instance running as a client can join it via Direct Connect.
 *
 * Singleplayer does not use this: it keeps the in-memory bridge. The dedicated
 * server is the counterpart that the multiplayer client connects to.
 *
 * Mirrors net.minecraft.server.dedicated.DedicatedServer at a high level,
 * without the configuration/properties layer.
 */
class DedicatedServer {
public:
    struct Options {
        int port = 25565;
        std::int64_t seed = 0;
        std::string worldName = "Server";
        std::string gameMode = "survival";
        int viewDistance = 8;
        double spawnX = 0.0;
        double spawnY = 80.0;
        double spawnZ = 0.0;
    };

    DedicatedServer();
    ~DedicatedServer();

    /// Initialize block/biome registries and start listening. Returns false on
    /// failure (e.g. port in use). assetRoot must point at the Minecraft assets
    /// directory so the chunk generator can register block names.
    bool start(const Options& options, const std::string& assetRoot);

    /// Block the calling thread until stop() is requested (e.g. by a signal).
    void run();

    /// Signal the server to stop and unblock run().
    void stop();

private:
    struct ClientSession;
    void onClientConnected(std::shared_ptr<::network::RemoteClientConnection> remote);

    Options options_;
    std::shared_ptr<::world::WorldSaveHandler> saveHandler_;
    std::shared_ptr<IntegratedServer> world_;
    std::unique_ptr<::network::ServerConnection> serverConnection_;
    std::function<const ::world::gen::BiomeDefinition&(int, int)> biomeLookup_;
    std::atomic<bool> running_{false};
    std::mutex runMutex_;
    std::condition_variable runCondition_;
    std::mutex sessionsMutex_;
    // The integrated-server world model currently serves one client at a time;
    // keep the active session alive here.
    std::shared_ptr<ClientSession> activeSession_;
};

} // namespace server
