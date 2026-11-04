#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Keep Alive packet (server to client)
 * Following Java's KeepAliveS2CPacket
 */
class KeepAliveS2CPacket : public Packet {
public:
    long id = 0;

    int getId() const override { return 0x20; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
