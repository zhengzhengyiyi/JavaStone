#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Entity Position packet (server to client)
 * Following Java's EntityPositionS2CPacket. Yaw/pitch are sent as floats
 * (degrees) since this protocol uses a private packet id, not the Java one.
 */
class EntityPositionS2CPacket : public Packet {
public:
    int id = 0;
    double x = 0;
    double y = 0;
    double z = 0;
    float yaw = 0;
    float pitch = 0;
    bool onGround = false;
    // Java CreeperEntity swell progress (0..~1.07): nonzero only while a
    // creeper's fuse is burning; drives the client inflate/flash animation.
    float swell = 0.0f;

    int getId() const override { return 0x7C; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
