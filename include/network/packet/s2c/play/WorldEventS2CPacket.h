#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * World event packet (server to client).
 * Mirrors net.minecraft.network.packet.s2c.play.WorldEventS2CPacket:
 * int eventId, packed BlockPos long, int data, bool global.
 * Event 2001 = block break (data = block state id, spawns crack
 * particles + break sound client-side).
 */
class WorldEventS2CPacket final : public Packet {
public:
    std::int32_t eventId = 0;
    std::int32_t x = 0, y = 0, z = 0;
    std::int32_t data = 0;
    bool global = false;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x22; }
};

} // namespace network::packet::s2c::play
