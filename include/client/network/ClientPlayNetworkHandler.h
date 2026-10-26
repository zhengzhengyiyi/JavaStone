#pragma once

#include "network/listener/ClientPlayPacketListener.h"
#include "network/packet/ChatMessageC2SPacket.h"
#include "network/NetworkConnection.h"
#include "network/Packet.h"

#include <functional>

namespace client::network {

/**
 * Client-side play network handler
 * Mirrors net.minecraft.client.network.ClientPlayNetworkHandler
 * - Sends packets to server
 * - Receives packets from server
 */
class ClientPlayNetworkHandler : public ::network::listener::ClientPlayPacketListener {
public:
    using SendPacketCallback = std::function<void(const ::network::Packet&)>;

    ClientPlayNetworkHandler(SendPacketCallback sendPacket);

    // Outgoing: send chat/command to server
    void sendChatMessage(const std::string& message);

    // Outgoing: send any packet to server
    void sendPacket(std::shared_ptr<::network::Packet> packet);

    // Incoming: receive packets from server
    void onGameJoin(const ::network::packet::s2c::play::GameJoinS2CPacket& packet) override;
    void onChunkData(const ::network::packet::s2c::play::ChunkDataS2CPacket& packet) override;
    void onChatMessage(const ::network::packet::s2c::play::ChatMessageS2CPacket& packet) override;
    void onPlayerPositionLook(const ::network::packet::s2c::play::PlayerPositionLookS2CPacket& packet) override;

    // Callback for UI to receive chat messages
    void setChatMessageCallback(std::function<void(const std::string&)> callback);

    // Callback for UI to receive chunk data
    void setChunkDataCallback(std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&)> callback);
    void setPlayerPositionCallback(std::function<void(double, double, double, float, float)> callback);

private:
    SendPacketCallback sendPacket_;
    std::function<void(const std::string&)> chatMessageCallback_;
    std::function<void(int, int, const std::vector<std::uint16_t>&, const std::vector<std::uint8_t>&)> chunkDataCallback_;
    std::function<void(double, double, double, float, float)> playerPositionCallback_;
};

} // namespace client::network
