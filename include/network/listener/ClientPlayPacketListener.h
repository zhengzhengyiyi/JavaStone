#pragma once

#include "network/listener/PacketListener.h"
#include "network/packet/ChunkDataS2CPacket.h"
#include "network/packet/ChatMessageS2CPacket.h"
#include "network/packet/GameJoinS2CPacket.h"
#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/packet/BlockUpdateS2CPacket.h"

namespace network::listener {

/**
 * Client-side play packet listener
 * Mirrors net.minecraft.network.listener.ClientPlayPacketListener
 */
class ClientPlayPacketListener : public PacketListener {
public:
    virtual ~ClientPlayPacketListener() = default;

    virtual void onGameJoin(const packet::s2c::play::GameJoinS2CPacket& packet) = 0;
    virtual void onChunkData(const packet::s2c::play::ChunkDataS2CPacket& packet) = 0;
    virtual void onChatMessage(const packet::s2c::play::ChatMessageS2CPacket& packet) = 0;
    virtual void onPlayerPositionLook(const packet::s2c::play::PlayerPositionLookS2CPacket& packet) = 0;
    virtual void onBlockUpdate(const packet::s2c::play::BlockUpdateS2CPacket& packet) = 0;
};

} // namespace network::listener
