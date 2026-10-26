#include "client/IntegratedClient.h"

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
        }
    });
}

void IntegratedClient::setChatMessageCallback(std::function<void(const std::string&)> callback) {
    networkHandler_->setChatMessageCallback(std::move(callback));
}

void IntegratedClient::setChunkDataCallback(std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&)> callback) {
    networkHandler_->setChunkDataCallback(std::move(callback));
}

} // namespace client
