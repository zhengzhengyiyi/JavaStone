#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Container Slot Update packet (server to client)
 * Following Java's ContainerSlotUpdateS2CPacket
 * Used to update a single inventory slot
 */
class ContainerSlotUpdateS2CPacket : public Packet {
public:
    int syncId = 0; // Container window ID
    int slot = 0; // Slot index
    inventory::ItemStack stack;

    int getId() const override { return 0x17; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
