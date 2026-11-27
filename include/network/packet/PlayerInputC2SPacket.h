#pragma once

#include "network/Packet.h"

namespace network::packet::c2s::play {

// Java PlayerInputC2SPacket (serverbound 0x1C): movement input flags, sent
// every tick while riding a vehicle.
class PlayerInputC2SPacket final : public Packet {
public:
    float sideways = 0.0f;
    float forward = 0.0f;
    bool jumping = false;
    bool sneaking = false;

    int getId() const override { return 0x1C; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
