#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Health Update packet (server to client)
 * Following Java's HealthUpdateS2CPacket
 */
class HealthUpdateS2CPacket : public Packet {
public:
    float health = 20.0f;
    int food = 20;
    float saturation = 5.0f;
    int air = 300;

    int getId() const override { return 0x48; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
