#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Container Property Update (server to client).
 * Java ContainerPropertyUpdateS2CPacket (0x15): one property per packet —
 * syncId (window id), propertyId (short), value (short). Furnace-family
 * containers use properties 0-3: lit-time-remaining, lit-total-time,
 * cook-time-remaining, cook-total-time.
 */
class ContainerPropertyUpdateS2CPacket final : public Packet {
public:
    int syncId = 0;
    int propertyId = 0;
    int value = 0;

    int getId() const override { return 0x8C; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
