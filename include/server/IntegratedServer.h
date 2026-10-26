#pragma once

#include "server/network/ServerPlayNetworkHandler.h"
#include "server/world/ServerWorld.h"
#include "server/world/ServerChunkManager.h"
#include "network/InMemoryNetworkBridge.h"
#include "network/Packet.h"
#include "world/gen/BiomeRegistry.h"

#include <memory>
#include <functional>

namespace server {

/**
 * Integrated server instance
 * Manages server-side game logic and network handling
 */
class IntegratedServer {
public:
    IntegratedServer();

    // Initialize server with world data
    void initialize(std::int64_t worldSeed,
                   std::function<const ::world::gen::BiomeDefinition&(int, int)> biomeLookup);

    // Connect to network bridge
    void connectToNetwork(::network::InMemoryNetworkBridge& bridge);

    // Update player position (for command source and chunk sending)
    void updatePlayerPosition(double x, double z);

    // Request chunks around player position (now async via ServerChunkManager)
    void requestChunksAroundPlayer(double x, double z, int viewDistance);

private:
    std::shared_ptr<network::ServerPlayNetworkHandler> networkHandler_;
    std::unique_ptr<world::ServerWorld> serverWorld_;
    std::unique_ptr<world::ServerChunkManager> chunkManager_;
    std::int64_t worldSeed_ = 0;
    double playerX_ = 0.0;
    double playerZ_ = 0.0;
    double prevPlayerX_ = 0.0;
    double prevPlayerZ_ = 0.0;
    std::function<const ::world::gen::BiomeDefinition&(int, int)> biomeLookup_;
};

} // namespace server
