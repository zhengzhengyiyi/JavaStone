#pragma once

#include "client/network/ClientPlayNetworkHandler.h"
#include "network/InMemoryNetworkBridge.h"
#include "network/Packet.h"

#include <memory>
#include <string>

namespace client {

/**
 * Integrated client network manager
 * Manages client-side network communication
 */
class IntegratedClient {
public:
    IntegratedClient();

    // Connect to network bridge
    void connectToNetwork(::network::InMemoryNetworkBridge& bridge);

    // Get the network handler for UI integration
    std::shared_ptr<network::ClientPlayNetworkHandler> getNetworkHandler() { return networkHandler_; }

    // Set callback for received chat messages
    void setChatMessageCallback(std::function<void(const std::string&)> callback);

    // Set callback for received chunk data
    void setChunkDataCallback(std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&)> callback);

    // Send player position to server
    void sendPlayerMovement(double x, double y, double z, float yaw, float pitch, bool onGround,
                            bool changePosition, bool changeLook);
    void requestChunksAroundPlayer(double x, double z, int viewDistance);
    void setPlayerPositionCallback(std::function<void(double, double, double, float, float)> callback);

private:
    std::shared_ptr<network::ClientPlayNetworkHandler> networkHandler_;
};

} // namespace client
