#pragma once

#include "network/listener/PacketListener.h"
#include "network/packet/ChatMessageC2SPacket.h"
#include "network/packet/PlayerMoveC2SPacket.h"
#include "network/packet/RequestChunksC2SPacket.h"

namespace network::listener {

/**
 * Server-side play packet listener
 * Mirrors net.minecraft.network.listener.ServerPlayPacketListener
 */
class ServerPlayPacketListener : public PacketListener {
public:
    virtual ~ServerPlayPacketListener() = default;

    virtual void onChatMessage(const packet::c2s::play::ChatMessageC2SPacket& packet) = 0;
    virtual void onPlayerMove(const packet::c2s::play::PlayerMoveC2SPacket& packet) = 0;
    virtual void onRequestChunks(const packet::c2s::play::RequestChunksC2SPacket& packet) = 0;
};

} // namespace network::listener
