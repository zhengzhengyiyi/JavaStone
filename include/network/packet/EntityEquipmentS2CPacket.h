#pragma once

#include "inventory/ItemStack.h"
#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Entity equipment update (server to client)
 * Emitted by the Java translator for Java EntityEquipmentUpdateS2CPacket (0x46).
 * slot uses Java EquipmentSlot ordinals: 0=mainhand, 1=offhand, 2=feet,
 * 3=legs, 4=chest, 5=head. tintColor is the leather dye RGB (-1 = untinted).
 * Private protocol id — never sent to a Java server.
 */
class EntityEquipmentS2CPacket : public Packet {
public:
    int entityId = 0;
    int slot = 0;
    inventory::ItemStack stack;
    int tintColor = -1;

    int getId() const override { return 0x8B; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
