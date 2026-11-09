#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::c2s::play {

/**
 * Player Interact Item packet (client to server)
 * Following Java's PlayerInteractItemC2SPacket
 * Used for item use in air (eating, bucket emptying, etc.)
 */
class PlayerInteractItemC2SPacket : public Packet {
public:
    int hand = 0; // Hand enum: 0 = main hand, 1 = off hand

    int getId() const override { return 0x2D; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
