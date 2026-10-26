#include "client/network/ClientPlayNetworkHandler.h"
#include "network/PacketByteBuf.h"

namespace client::network {

ClientPlayNetworkHandler::ClientPlayNetworkHandler(SendPacketCallback sendPacket)
    : sendPacket_(std::move(sendPacket)) {
}

void ClientPlayNetworkHandler::sendChatMessage(const std::string& message) {
    ::network::packet::c2s::play::ChatMessageC2SPacket packet;
    packet.chatMessage = message;
    sendPacket_(packet);
}

void ClientPlayNetworkHandler::sendPacket(std::shared_ptr<::network::Packet> packet) {
    sendPacket_(*packet);
}

void ClientPlayNetworkHandler::onGameJoin(const ::network::packet::s2c::play::GameJoinS2CPacket& packet) {
    // TODO: Handle game join - initialize world, spawn player, etc.
}

void ClientPlayNetworkHandler::onChunkData(const ::network::packet::s2c::play::ChunkDataS2CPacket& packet) {
    // Forward chunk data to UI callback
    if (chunkDataCallback_) {
        chunkDataCallback_(packet.chunkX, packet.chunkZ, packet.blocks, packet.biomes);
    }
}

void ClientPlayNetworkHandler::onChatMessage(const ::network::packet::s2c::play::ChatMessageS2CPacket& packet) {
    if (chatMessageCallback_) {
        chatMessageCallback_(packet.message);
    }
}

void ClientPlayNetworkHandler::onPlayerPositionLook(
    const ::network::packet::s2c::play::PlayerPositionLookS2CPacket& packet) {
    if (playerPositionCallback_) {
        playerPositionCallback_(packet.x, packet.y, packet.z, packet.yaw, packet.pitch);
    }
}

void ClientPlayNetworkHandler::setChatMessageCallback(std::function<void(const std::string&)> callback) {
    chatMessageCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setChunkDataCallback(std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&)> callback) {
    chunkDataCallback_ = std::move(callback);
}

void ClientPlayNetworkHandler::setPlayerPositionCallback(
    std::function<void(double, double, double, float, float)> callback) {
    playerPositionCallback_ = std::move(callback);
}

} // namespace client::network
