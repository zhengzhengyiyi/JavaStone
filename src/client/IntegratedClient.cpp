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
    // Weak handler: the bridge's dispatch thread can outlive this client
    // during teardown — drop packets instead of dereferencing a dead this.
    std::weak_ptr<network::ClientPlayNetworkHandler> weakHandler = networkHandler_;
    bridge.setServerToClientCallback([weakHandler](const ::network::Packet& packet) {
        if (auto handler = weakHandler.lock()) handler->handlePacket(packet);
    });
}

void IntegratedClient::connectToRemote(std::shared_ptr<::network::ClientConnection> connection) {
    usesVanillaJavaProtocol_ = true;
    // Outgoing: serialize every packet over the TCP socket. The handler
    // holds the connection alive so sendPacket never dereferences a dead
    // socket wrapper during teardown.
    networkHandler_ = std::make_shared<network::ClientPlayNetworkHandler>(
        [connection](const ::network::Packet& packet) {
            connection->send(packet);
        }
    );
    networkHandler_->setVanillaJavaProtocol(true);
    // Hold incoming packets until InGameScreen finishes registering its UI
    // callbacks, then flush — otherwise the initial Inventory/chat/entity
    // packets in the join window are silently dropped.
    networkHandler_->setInputBuffering(true);

    // Incoming: the socket codec decodes server->client packets and hands them
    // to the same dispatch used by the in-memory path. Weak handler: the
    // receive thread can still be inside feed() while the screen/client is
    // being destroyed on the main thread (server-initiated disconnect) —
    // dropping the packet is safe, dereferencing a dead handler is not.
    std::weak_ptr<network::ClientPlayNetworkHandler> weakHandler = networkHandler_;
    connection->getNetworkConnection().setPacketHandler(
        [weakHandler](std::unique_ptr<::network::Packet> packet) {
            if (auto handler = weakHandler.lock())
                handler->handlePacket(std::move(packet));
        }
    );

    // Replay play packets that arrived during the ConnectScreen ->
    // InGameScreen handoff (they were buffered, not dropped).
    const std::size_t earlyCount = connection->getNetworkConnection().earlyPacketCount();
    for (auto& packet : connection->getNetworkConnection().drainEarlyPackets()) {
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
    if (usesVanillaJavaProtocol_ && !receivedServerPosition_) {
        ::util::Logger::debug("Net", "1.16.1 suppressed PlayerMove before server position");
        return;
    }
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
    networkHandler_->setPlayerPositionCallback([this, callback = std::move(callback)]
        (double x, double y, double z, float yaw, float pitch, int flags) mutable {
            receivedServerPosition_ = true;
            ::util::Logger::debug("Net", "1.16.1 server position received: " +
                std::to_string(x) + " " + std::to_string(y) + " " + std::to_string(z));
            if (callback) callback(x, y, z, yaw, pitch, flags);
        });
}

void IntegratedClient::setGameJoinCallback(
    std::function<void(const ::network::packet::s2c::play::GameJoinS2CPacket&)> callback) {
    networkHandler_->setGameJoinCallback(std::move(callback));
}

} // namespace client
