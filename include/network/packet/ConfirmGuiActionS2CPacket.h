#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * GUI action confirmation (server to client).
 * Produced by the Java translator for Java ConfirmGuiActionS2CPacket (0x12);
 * the client must echo it back as ConfirmGuiActionC2SPacket or the server
 * keeps the container input-locked.
 */
class ConfirmGuiActionS2CPacket final : public Packet {
public:
    int syncId = 0;
    std::int16_t actionId = 0;
    bool accepted = false;

    int getId() const override { return 0x88; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
