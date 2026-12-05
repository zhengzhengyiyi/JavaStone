#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

namespace network::packet::c2s::play {

// Private-protocol enchanting-table slot sync: slot 0 is the item being
// enchanted, slot 1 is the lapis lazuli stack (Java EnchantingTableContainer
// BasicInventory slots 0/1).
class SetEnchantingSlotC2SPacket final : public Packet {
public:
    int slot = -1; // 0 = item, 1 = lapis
    inventory::ItemStack stack;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x86; }
};

} // namespace network::packet::c2s::play
