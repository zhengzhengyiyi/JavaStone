#pragma once

#include "network/Packet.h"

namespace network::packet::s2c::play {

// Java WorldTimeUpdateS2CPacket (0x4E): world age + time-of-day in ticks.
class WorldTimeUpdateS2CPacket final : public Packet {
public:
    std::int64_t time = 0;
    std::int64_t timeOfDay = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x4E; }
};

} // namespace network::packet::s2c::play
