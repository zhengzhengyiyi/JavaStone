#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

namespace network::packet::c2s::play {

/**
 * Drop Item Stack packet (client to server)
 * Private extension: the player dropped a stack held on the cursor (Java's
 * Container.close) or threw a slot stack with Q (SlotActionType.THROW).
 * The integrated server turns it into an item entity.
 */
class DropItemStackC2SPacket final : public Packet {
public:
    inventory::ItemStack stack;

    int getId() const override { return 0x84; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
