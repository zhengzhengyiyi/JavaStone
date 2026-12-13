#pragma once

#include "client/network/ClientPlayNetworkHandler.h"
#include "network/InMemoryNetworkBridge.h"
#include "network/Packet.h"

#include <memory>
#include <string>

namespace network { class ClientConnection; }

namespace client {

/**
 * Integrated client network manager
 * Manages client-side network communication
 */
class IntegratedClient {
public:
    IntegratedClient();

    // Connect to an in-memory bridge (singleplayer: client + server in one
    // process). Packets are passed as objects, no serialization.
    void connectToNetwork(::network::InMemoryNetworkBridge& bridge);

    // Connect to a real remote server over a TCP socket (multiplayer /
    // direct connect). Packets are serialized over the wire.
    void connectToRemote(std::shared_ptr<::network::ClientConnection> connection);

    // Get the network handler for UI integration
    std::shared_ptr<network::ClientPlayNetworkHandler> getNetworkHandler() { return networkHandler_; }

    // Set callback for received chat messages (componentJson preserves Java text components)
    void setChatMessageCallback(std::function<void(const std::string&, const std::string&)> callback);

    // Set callback for received chunk data (dimension = world::Dimension
    // ordinal so the client can drop stale chunks from other dimensions)
    void setChunkDataCallback(std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&, int dimension)> callback);
    // Set callback for dimension changes (portal travel)
    void setDimensionChangeCallback(std::function<void(const ::network::packet::s2c::play::DimensionChangeS2CPacket&)> callback);

    // Send player position to server
    void sendPlayerMovement(double x, double y, double z, float yaw, float pitch, bool onGround,
                            bool changePosition, bool changeLook);
    void requestChunksAroundPlayer(double x, double z, int viewDistance);
    void setPlayerPositionCallback(std::function<void(double, double, double, float, float, int)> callback);
    void setGameJoinCallback(std::function<void(const ::network::packet::s2c::play::GameJoinS2CPacket&)> callback);

private:
    std::shared_ptr<network::ClientPlayNetworkHandler> networkHandler_;
    bool usesVanillaJavaProtocol_ = false;
    bool receivedServerPosition_ = false;
};

} // namespace client
