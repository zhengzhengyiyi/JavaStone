#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

namespace network::packet::c2s::play {

class SetInventorySlotC2SPacket final : public Packet {
public:
    // Unified slot index: 0-35 main, 36-39 armor, 40 off-hand.
    int slot = 0;
    inventory::ItemStack stack;

    int getId() const override { return 0x7F; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
