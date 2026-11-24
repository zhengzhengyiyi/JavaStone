#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

#include <array>

namespace network::packet::s2c::play {

/**
 * Open Crafting Table packet (server to client)
 * Private extension: opens the 3x3 crafting GUI and fills its grid plus
 * the computed result slot.
 */
class OpenCraftingTableS2CPacket : public Packet {
public:
    int blockX = 0;
    int blockY = 0;
    int blockZ = 0;
    // Exactly 9 entries (3x3 grid, row-major), index 0 = top-left.
    std::array<inventory::ItemStack, 9> grid{};
    inventory::ItemStack result;

    int getId() const override { return 0x82; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
