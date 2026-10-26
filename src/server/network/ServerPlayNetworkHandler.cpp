#include "server/network/ServerPlayNetworkHandler.h"
#include "network/packet/ChatMessageS2CPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "world/ChunkDistance.h"
#include <cmath>
#include <sstream>

namespace server::network {

ServerPlayNetworkHandler::ServerPlayNetworkHandler(SendPacketCallback sendPacket)
    : sendPacket_(std::move(sendPacket)) {
}

void ServerPlayNetworkHandler::onChatMessage(const ::network::packet::c2s::play::ChatMessageC2SPacket& packet) {
    const std::string& message = packet.chatMessage;

    // Check if it's a command (starts with /)
    if (!message.empty() && message[0] == '/') {
        // Extract command and arguments
        std::istringstream input(message);
        std::string commandLine;
        input >> commandLine; // Skip the /

        // Get the rest as arguments
        std::string rest;
        std::getline(input, rest);

        // Execute command
        auto result = commandManager_.execute(commandLine, commandSource_);

        // Send result back to client
        sendChatMessage(result.message);
    } else {
        // Regular chat message - echo back for now
        sendChatMessage("Chat: " + message);
    }
}

void ServerPlayNetworkHandler::onPlayerMove(const ::network::packet::c2s::play::PlayerMoveC2SPacket& packet) {
    const double x = packet.getX(playerX_);
    const double y = packet.getY(playerY_);
    const double z = packet.getZ(playerZ_);
    const float yaw = packet.getYaw(playerYaw_);
    const float pitch = packet.getPitch(playerPitch_);
    const bool valid = std::isfinite(x) && std::isfinite(y) && std::isfinite(z) &&
                       std::isfinite(yaw) && std::isfinite(pitch) &&
                       std::abs(x) < 30000000.0 && std::abs(z) < 30000000.0 &&
                       y >= -2048.0 && y <= 4096.0;
    if (!valid) {
        if (hasPlayerPosition_) {
            ::network::packet::s2c::play::PlayerPositionLookS2CPacket correction;
            correction.x = playerX_;
            correction.y = playerY_;
            correction.z = playerZ_;
            correction.yaw = playerYaw_;
            correction.pitch = playerPitch_;
            sendPacket_(correction);
        }
        return;
    }

    playerX_ = x;
    playerY_ = y;
    playerZ_ = z;
    playerYaw_ = yaw;
    playerPitch_ = pitch;
    hasPlayerPosition_ = true;
    if (playerPositionCallback_) playerPositionCallback_(playerX_, playerZ_);
}

void ServerPlayNetworkHandler::onRequestChunks(
    const ::network::packet::c2s::play::RequestChunksC2SPacket& packet) {
    if (!std::isfinite(packet.x) || !std::isfinite(packet.z) ||
        std::abs(packet.x) >= 30000000.0 || std::abs(packet.z) >= 30000000.0) return;
    if (chunkRequestCallback_) {
        chunkRequestCallback_(packet.x, packet.z,
            world::ChunkDistance::clampClientViewDistance(packet.viewDistance));
    }
}

void ServerPlayNetworkHandler::sendChatMessage(const std::string& message) {
    ::network::packet::s2c::play::ChatMessageS2CPacket packet;
    packet.message = message;
    packet.type = 0; // Chat message type
    sendPacket_(packet);
}

void ServerPlayNetworkHandler::sendPacket(std::shared_ptr<::network::Packet> packet) {
    sendPacket_(*packet);
}

void ServerPlayNetworkHandler::setCommandSource(const server::command::CommandSource& source) {
    commandSource_ = source;
}

void ServerPlayNetworkHandler::setPlayerPositionCallback(PlayerPositionCallback callback) {
    playerPositionCallback_ = std::move(callback);
}

void ServerPlayNetworkHandler::setChunkRequestCallback(ChunkRequestCallback callback) {
    chunkRequestCallback_ = std::move(callback);
}

} // namespace server::network
