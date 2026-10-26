#include "client/IntegratedClient.h"
#include "network/packet/PlayerMoveC2SPacket.h"
#include "network/packet/RequestChunksC2SPacket.h"

namespace client {

IntegratedClient::IntegratedClient() {
    networkHandler_ = std::make_shared<network::ClientPlayNetworkHandler>(
        [this](const ::network::Packet& packet) {
            // Send packet to server via bridge
            // This will be set in connectToNetwork
        }
    );
}

void IntegratedClient::connectToNetwork(::network::InMemoryNetworkBridge& bridge) {
    // Set up client's send callback to send to server
    networkHandler_ = std::make_shared<network::ClientPlayNetworkHandler>(
        [&bridge](const ::network::Packet& packet) {
            bridge.sendClientToServer(packet);
        }
    );

    // Set up bridge to route server packets to client
    bridge.setServerToClientCallback([this](const ::network::Packet& packet) {
        // Process packet based on type
        if (auto chatPacket = dynamic_cast<const ::network::packet::s2c::play::ChatMessageS2CPacket*>(&packet)) {
            networkHandler_->onChatMessage(*chatPacket);
        } else if (auto gameJoinPacket = dynamic_cast<const ::network::packet::s2c::play::GameJoinS2CPacket*>(&packet)) {
            networkHandler_->onGameJoin(*gameJoinPacket);
        } else if (auto chunkPacket = dynamic_cast<const ::network::packet::s2c::play::ChunkDataS2CPacket*>(&packet)) {
            networkHandler_->onChunkData(*chunkPacket);
        } else if (auto positionPacket = dynamic_cast<const ::network::packet::s2c::play::PlayerPositionLookS2CPacket*>(&packet)) {
            networkHandler_->onPlayerPositionLook(*positionPacket);
        }
    });
}

void IntegratedClient::setChatMessageCallback(std::function<void(const std::string&)> callback) {
    networkHandler_->setChatMessageCallback(std::move(callback));
}

void IntegratedClient::setChunkDataCallback(std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&)> callback) {
    networkHandler_->setChunkDataCallback(std::move(callback));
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
    auto packet = std::make_shared<::network::packet::c2s::play::RequestChunksC2SPacket>();
    packet->x = x;
    packet->z = z;
    packet->viewDistance = viewDistance;
    networkHandler_->sendPacket(packet);
}

void IntegratedClient::setPlayerPositionCallback(
    std::function<void(double, double, double, float, float)> callback) {
    networkHandler_->setPlayerPositionCallback(std::move(callback));
}

} // namespace client
