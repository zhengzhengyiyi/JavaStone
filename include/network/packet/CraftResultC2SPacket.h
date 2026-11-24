#pragma once

#include "network/Packet.h"
#include "inventory/ItemStack.h"

namespace network::packet::c2s::play {

/**
 * Craft Result packet (client to server)
 * Private extension: the player clicked the crafting result slot; `carried`
 * is the cursor stack after the predicted craft.
 */
class CraftResultC2SPacket final : public Packet {
public:
    inventory::ItemStack carried;

    int getId() const override { return 0x83; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
