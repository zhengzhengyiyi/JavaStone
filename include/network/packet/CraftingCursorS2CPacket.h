#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

namespace network::packet::s2c::play {

/**
 * Crafting Cursor packet (server to client)
 * Private extension: the item stack held by the mouse cursor inside the
 * crafting GUI, updated after a craft action.
 */
class CraftingCursorS2CPacket : public Packet {
public:
    inventory::ItemStack carried;

    int getId() const override { return 0x84; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
