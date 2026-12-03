#pragma once

#include "network/listener/PacketListener.h"
#include "network/packet/ChatMessageC2SPacket.h"
#include "network/packet/PlayerMoveC2SPacket.h"
#include "network/packet/RequestChunksC2SPacket.h"
#include "network/packet/PlayerActionC2SPacket.h"
#include "network/packet/PlayerInteractBlockC2CPacket.h"
#include "network/packet/UpdateSelectedSlotC2SPacket.h"
#include "network/packet/ClientCommandC2SPacket.h"
#include "network/packet/PlayerInteractEntityC2SPacket.h"
#include "network/packet/TeleportConfirmC2SPacket.h"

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
    virtual void onPlayerAction(const packet::c2s::play::PlayerActionC2SPacket& packet) = 0;
    virtual void onPlayerInteractBlock(const packet::c2s::play::PlayerInteractBlockC2CPacket& packet) = 0;
    virtual void onUpdateSelectedSlot(const packet::c2s::play::UpdateSelectedSlotC2SPacket& packet) = 0;
    virtual void onClientCommand(const packet::c2s::play::ClientCommandC2SPacket& packet) = 0;
    virtual void onPlayerInteractEntity(const packet::c2s::play::PlayerInteractEntityC2SPacket& packet) = 0;
    // Java ServerGamePacketListenerImpl.handleAcceptTeleportPacket: the
    // client confirms the teleportId from PlayerPositionLookS2CPacket;
    // movement packets are ignored until it arrives.
    virtual void onTeleportConfirm(const packet::c2s::play::TeleportConfirmC2SPacket& packet) {}
};

} // namespace network::listener
