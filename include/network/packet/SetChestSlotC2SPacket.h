#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

namespace network::packet::c2s::play {

/**
 * Set Chest Slot packet (client to server)
 * Private extension: window slot 0-26 while a chest GUI is open.
 */
class SetChestSlotC2SPacket final : public Packet {
public:
    int slot = 0;
    inventory::ItemStack stack;

    int getId() const override { return 0x80; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
