#pragma once

#include "network/Packet.h"

namespace network::packet::s2c::play {

// Java CooldownUpdateS2CPacket (play clientbound 0x17): item + remaining
// cooldown in ticks. 0 clears the cooldown.
class CooldownUpdateS2CPacket final : public Packet {
public:
    int itemId = -1;
    int cooldown = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x17; }
};

} // namespace network::packet::s2c::play
