#pragma once

#include "network/listener/PacketListener.h"

namespace network::packet::c2s::play {
class AdvancementTabC2SPacket;
class BoatPaddleStateC2SPacket;
class BookUpdateC2SPacket;
class ChatMessageC2SPacket;
class ClientCommandC2SPacket;
class CloseContainerC2SPacket;
class CraftResultC2SPacket;
class DropItemStackC2SPacket;
class EnchantItemC2SPacket;
class KeepAliveC2SPacket;
class MerchantTradeC2SPacket;
class PlayerActionC2SPacket;
class PlayerInputC2SPacket;
class PlayerInteractBlockC2CPacket;
class PlayerInteractEntityC2SPacket;
class PlayerInteractItemC2SPacket;
class PlayerMoveC2SPacket;
class RenameItemC2SPacket;
class RequestChunksC2SPacket;
class SetChestSlotC2SPacket;
class SetCraftingSlotC2SPacket;
class SetEnchantingSlotC2SPacket;
class SetInventorySlotC2SPacket;
class TeleportConfirmC2SPacket;
class UpdateSelectedSlotC2SPacket;
class VehicleMoveC2SPacket;
} // namespace network::packet::c2s::play

namespace network::listener {

/**
 * Server-side play packet listener
 * Mirrors net.minecraft.network.listener.ServerPlayPacketListener —
 * one method per C2S play packet the server dispatches. Implemented by
 * ServerPlayNetworkHandler.
 */
class ServerPlayPacketListener : public PacketListener {
public:
    virtual ~ServerPlayPacketListener() = default;

    virtual void onChatMessage(const ::network::packet::c2s::play::ChatMessageC2SPacket& packet) = 0;
    virtual void onPlayerMove(const ::network::packet::c2s::play::PlayerMoveC2SPacket& packet) = 0;
    virtual void onRequestChunks(const ::network::packet::c2s::play::RequestChunksC2SPacket& packet) = 0;
    virtual void onPlayerAction(const ::network::packet::c2s::play::PlayerActionC2SPacket& packet) = 0;
    virtual void onPlayerInteractBlock(const ::network::packet::c2s::play::PlayerInteractBlockC2CPacket& packet) = 0;
    virtual void onPlayerInteractItem(const ::network::packet::c2s::play::PlayerInteractItemC2SPacket& packet) = 0;
    virtual void onUpdateSelectedSlot(const ::network::packet::c2s::play::UpdateSelectedSlotC2SPacket& packet) = 0;
    virtual void onSetInventorySlot(const ::network::packet::c2s::play::SetInventorySlotC2SPacket& packet) = 0;
    virtual void onSetChestSlot(const ::network::packet::c2s::play::SetChestSlotC2SPacket& packet) = 0;
    virtual void onSetCraftingSlot(const ::network::packet::c2s::play::SetCraftingSlotC2SPacket& packet) = 0;
    virtual void onCraftResult(const ::network::packet::c2s::play::CraftResultC2SPacket& packet) = 0;
    virtual void onCloseContainer(const ::network::packet::c2s::play::CloseContainerC2SPacket& packet) = 0;
    virtual void onDropItemStack(const ::network::packet::c2s::play::DropItemStackC2SPacket& packet) = 0;
    virtual void onRenameItem(const ::network::packet::c2s::play::RenameItemC2SPacket& packet) = 0;
    virtual void onMerchantTrade(const ::network::packet::c2s::play::MerchantTradeC2SPacket& packet) = 0;
    virtual void onSetEnchantingSlot(const ::network::packet::c2s::play::SetEnchantingSlotC2SPacket& packet) = 0;
    virtual void onEnchantItem(const ::network::packet::c2s::play::EnchantItemC2SPacket& packet) = 0;
    virtual void onBookUpdate(const ::network::packet::c2s::play::BookUpdateC2SPacket& packet) = 0;
    virtual void onAdvancementTab(const ::network::packet::c2s::play::AdvancementTabC2SPacket& packet) = 0;
    virtual void onClientCommand(const ::network::packet::c2s::play::ClientCommandC2SPacket& packet) = 0;
    virtual void onPlayerInteractEntity(const ::network::packet::c2s::play::PlayerInteractEntityC2SPacket& packet) = 0;
    virtual void onVehicleMove(const ::network::packet::c2s::play::VehicleMoveC2SPacket& packet) = 0;
    virtual void onBoatPaddleState(const ::network::packet::c2s::play::BoatPaddleStateC2SPacket& packet) = 0;
    virtual void onPlayerInput(const ::network::packet::c2s::play::PlayerInputC2SPacket& packet) = 0;
    virtual void onKeepAlive(const ::network::packet::c2s::play::KeepAliveC2SPacket& packet) = 0;
    virtual void onTeleportConfirm(const ::network::packet::c2s::play::TeleportConfirmC2SPacket& packet) = 0;
};

} // namespace network::listener
