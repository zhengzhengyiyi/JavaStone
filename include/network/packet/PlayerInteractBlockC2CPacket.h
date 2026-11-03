#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::c2s::play {

/**
 * Player Interact Block packet (client to server)
 * Following Java's PlayerInteractBlockC2SPacket
 * Used for block breaking, placing, and interacting
 */
class PlayerInteractBlockC2CPacket : public Packet {
public:
    enum class Hand {
        MAIN_HAND = 0,
        OFF_HAND = 1
    };

    int hand = 0; // Hand enum
    int blockX = 0;
    int blockY = 0;
    int blockZ = 0;
    int face = 0;
    float hitX = 0.5f;
    float hitY = 0.5f;
    float hitZ = 0.5f;
    bool insideBlock = false;

    int getId() const override { return 0x2C; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::c2s::play
