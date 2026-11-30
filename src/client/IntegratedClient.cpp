#include "client/IntegratedClient.h"
#include "network/ClientConnection.h"
#include "network/packet/PlayerMoveC2SPacket.h"
#include "network/packet/RequestChunksC2SPacket.h"
#include "util/Logger.h"

namespace client {

IntegratedClient::IntegratedClient() {
    networkHandler_ = std::make_shared<network::ClientPlayNetworkHandler>(
        [](const ::network::Packet&) {
            // No-op until connectToNetwork/connectToRemote wires a transport.
        }
    );
}

void IntegratedClient::connectToNetwork(::network::InMemoryNetworkBridge& bridge) {
    usesVanillaJavaProtocol_ = false;
    // Set up client's send callback to send to server
    networkHandler_ = std::make_shared<network::ClientPlayNetworkHandler>(
        [&bridge](const ::network::Packet& packet) {
            bridge.sendClientToServer(packet);
        }
    );

    // Set up bridge to route server packets to client (single shared dispatch).
    bridge.setServerToClientCallback([this](const ::network::Packet& packet) {
        networkHandler_->handlePacket(packet);
    });
}

void IntegratedClient::connectToRemote(::network::ClientConnection& connection) {
    usesVanillaJavaProtocol_ = true;
    // Outgoing: serialize every packet over the TCP socket.
    networkHandler_ = std::make_shared<network::ClientPlayNetworkHandler>(
        [&connection](const ::network::Packet& packet) {
            connection.send(packet);
        }
    );
    networkHandler_->setVanillaJavaProtocol(true);
    // Hold incoming packets until InGameScreen finishes registering its UI
    // callbacks, then flush — otherwise the initial Inventory/chat/entity
    // packets in the join window are silently dropped.
    networkHandler_->setInputBuffering(true);

    // Incoming: the socket codec decodes server->client packets and hands them
    // to the same dispatch used by the in-memory path.
    connection.getNetworkConnection().setPacketHandler(
        [this](std::unique_ptr<::network::Packet> packet) {
            networkHandler_->handlePacket(std::move(packet));
        }
    );

    // Replay play packets that arrived during the ConnectScreen ->
    // InGameScreen handoff (they were buffered, not dropped).
    const std::size_t earlyCount = connection.getNetworkConnection().earlyPacketCount();
    for (auto& packet : connection.getNetworkConnection().drainEarlyPackets()) {
        networkHandler_->handlePacket(std::move(packet));
    }
    if (earlyCount > 0) {
        ::util::Logger::debug("Net", "Replayed " + std::to_string(earlyCount) +
            " buffered play packet(s) after world join");
    }
}

void IntegratedClient::setChatMessageCallback(std::function<void(const std::string&, const std::string&)> callback) {
    networkHandler_->setChatMessageCallback(std::move(callback));
}

void IntegratedClient::setChunkDataCallback(std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&, int)> callback) {
    networkHandler_->setChunkDataCallback(std::move(callback));
}

void IntegratedClient::setDimensionChangeCallback(
    std::function<void(const ::network::packet::s2c::play::DimensionChangeS2CPacket&)> callback) {
    networkHandler_->setDimensionChangeCallback(std::move(callback));
}

void IntegratedClient::sendPlayerMovement(double x, double y, double z, float yaw, float pitch, bool onGround,
                                          bool changePosition, bool changeLook) {
    using namespace ::network::packet::c2s::play;
    std::shared_ptr<::network::Packet> packet;
    if (changePosition && changeLook) {
        packet = std::make_shared<PlayerMoveC2SPacket_Both>(x, y, z, yaw, pitch, onGround);
    } else if (changePosition) {
        packet = std::make_shared<PlayerMoveC2SPacket_PositionOnly>(x, y, z, onGround);
    } else if (changeLook) {
        packet = std::make_shared<PlayerMoveC2SPacket_LookOnly>(yaw, pitch, onGround);
    } else {
        packet = std::make_shared<PlayerMoveC2SPacket>();
        static_cast<PlayerMoveC2SPacket&>(*packet).onGround = onGround;
    }
    networkHandler_->sendPacket(packet);
}

void IntegratedClient::requestChunksAroundPlayer(double x, double z, int viewDistance) {
    if (usesVanillaJavaProtocol_) return;
    auto packet = std::make_shared<::network::packet::c2s::play::RequestChunksC2SPacket>();
    packet->x = x;
    packet->z = z;
    packet->viewDistance = viewDistance;
    networkHandler_->sendPacket(packet);
}

void IntegratedClient::setPlayerPositionCallback(
    std::function<void(double, double, double, float, float, int)> callback) {
    networkHandler_->setPlayerPositionCallback(std::move(callback));
}

void IntegratedClient::setGameJoinCallback(
    std::function<void(const ::network::packet::s2c::play::GameJoinS2CPacket&)> callback) {
    networkHandler_->setGameJoinCallback(std::move(callback));
}

} // namespace client
