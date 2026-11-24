#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

namespace network::packet::c2s::play {

/**
 * Set Crafting Slot packet (client to server)
 * Private extension: crafting-grid slot 0-8 while the crafting GUI is open.
 */
class SetCraftingSlotC2SPacket final : public Packet {
public:
    int slot = 0;
    inventory::ItemStack stack;

    int getId() const override { return 0x82; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
