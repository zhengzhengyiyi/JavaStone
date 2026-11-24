#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

#include <cstdint>
#include <utility>
#include <vector>

namespace network::packet::s2c::play {

/**
 * Inventory sync packet produced by the Java translator. Slots are already
 * mapped to JavaStone's unified player-inventory indices.
 */
class InventoryS2CPacket : public Packet {
public:
    int syncId = 0;
    std::vector<std::pair<int, inventory::ItemStack>> slots;

    int getId() const override { return 0x14; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
