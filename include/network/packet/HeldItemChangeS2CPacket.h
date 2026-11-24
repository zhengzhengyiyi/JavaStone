#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Server-to-client held-item change packet.
 * Mirrors net.minecraft.network.packet.s2c.play.HeldItemChangeS2CPacket.
 */
class HeldItemChangeS2CPacket final : public Packet {
public:
    std::int32_t slot = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x3F; }
};

} // namespace network::packet::s2c::play
