#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Close Container packet (server to client)
 * Produced by the Java translator for Java CloseContainerS2CPacket (0x13).
 */
class CloseContainerS2CPacket final : public Packet {
public:
    int syncId = 0;

    int getId() const override { return 0x87; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
