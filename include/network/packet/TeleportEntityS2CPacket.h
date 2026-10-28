#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Entity Position packet (server to client)
 * Following Java's EntityPositionS2CPacket
 */
class EntityPositionS2CPacket : public Packet {
public:
    int id = 0;
    double x = 0;
    double y = 0;
    double z = 0;
    char yaw = 0;
    char pitch = 0;
    bool onGround = false;

    int getId() const override { return 0x26; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
