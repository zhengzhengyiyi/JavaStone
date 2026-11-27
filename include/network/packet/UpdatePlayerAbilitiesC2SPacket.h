#pragma once

#include "network/Packet.h"

namespace network::packet::c2s::play {

// Java UpdatePlayerAbilitiesC2SPacket (serverbound 0x19): sent when the
// player's abilities change (flying toggle, walk/fly speed).
class UpdatePlayerAbilitiesC2SPacket final : public Packet {
public:
    bool invulnerable = false;
    bool flying = false;
    bool allowFlying = false;
    bool creativeMode = false;
    float flySpeed = 0.05f;
    float walkSpeed = 0.1f;

    int getId() const override { return 0x19; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
