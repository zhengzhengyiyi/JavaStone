#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::c2s::play {

/**
 * Keep Alive packet (client to server)
 * Following Java's KeepAliveC2SPacket
 */
class KeepAliveC2SPacket : public Packet {
public:
    long id = 0;

    int getId() const override { return 0x0F; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
