#pragma once

#include "network/listener/ServerPlayPacketListener.h"
#include "network/packet/ChatMessageC2SPacket.h"
#include "network/Packet.h"
#include "server/command/CommandManager.h"

#include <functional>

namespace server::network {

/**
 * Server-side play network handler
 * Mirrors net.minecraft.server.network.ServerPlayNetworkHandler
 * - Receives packets from client
 * - Sends packets to client
 */
class ServerPlayNetworkHandler : public ::network::listener::ServerPlayPacketListener {
public:
    using SendPacketCallback = std::function<void(const ::network::Packet&)>;
    using PlayerPositionCallback = std::function<void(double, double)>;
    using ChunkRequestCallback = std::function<void(double, double, int)>;

    ServerPlayNetworkHandler(SendPacketCallback sendPacket);

    // Incoming: receive packets from client
    void onChatMessage(const ::network::packet::c2s::play::ChatMessageC2SPacket& packet) override;
    void onPlayerMove(const ::network::packet::c2s::play::PlayerMoveC2SPacket& packet) override;
    void onRequestChunks(const ::network::packet::c2s::play::RequestChunksC2SPacket& packet) override;

    // Outgoing: send messages to client
    void sendChatMessage(const std::string& message);

    // Send any packet to client
    void sendPacket(std::shared_ptr<::network::Packet> packet);

    // Set command source (player position, world seed, biome lookup)
    void setCommandSource(const server::command::CommandSource& source);
    void setPlayerPositionCallback(PlayerPositionCallback callback);
    void setChunkRequestCallback(ChunkRequestCallback callback);

private:
    SendPacketCallback sendPacket_;
    server::command::CommandManager commandManager_;
    server::command::CommandSource commandSource_;
    PlayerPositionCallback playerPositionCallback_;
    ChunkRequestCallback chunkRequestCallback_;
    double playerX_ = 0.0;
    double playerY_ = 0.0;
    double playerZ_ = 0.0;
    float playerYaw_ = 0.0f;
    float playerPitch_ = 0.0f;
    bool hasPlayerPosition_ = false;
};

} // namespace server::network
