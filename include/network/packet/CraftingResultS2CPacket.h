#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

namespace network::packet::s2c::play {

/**
 * Crafting Result packet (server to client)
 * Private extension: authoritative result-slot contents for the open
 * crafting table, sent on open and after every grid change.
 */
class CraftingResultS2CPacket : public Packet {
public:
    inventory::ItemStack result;

    int getId() const override { return 0x83; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
