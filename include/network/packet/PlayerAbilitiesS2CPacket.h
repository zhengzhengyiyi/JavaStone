#pragma once

#include "network/Packet.h"

namespace network::packet::s2c::play {

// Java PlayerAbilitiesS2CPacket (play clientbound 0x31): flags byte
// (invulnerable/flying/allowFlying/creativeMode) + flySpeed + walkSpeed.
class PlayerAbilitiesS2CPacket final : public Packet {
public:
    bool invulnerable = false;
    bool flying = false;
    bool allowFlying = false;
    bool creativeMode = false;
    float flySpeed = 0.05f;
    float walkSpeed = 0.1f;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x31; }
};

} // namespace network::packet::s2c::play
