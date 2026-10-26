#include "server/network/ServerPlayNetworkHandler.h"
#include "network/packet/ChatMessageS2CPacket.h"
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
    // TODO: Handle player movement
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

} // namespace server::network
