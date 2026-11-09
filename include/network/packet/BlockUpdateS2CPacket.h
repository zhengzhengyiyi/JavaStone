#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Block Update packet (server to client)
 * Following Java's BlockUpdateS2CPacket
 * Used to notify client of block changes (breaking, placing, etc.)
 */
class BlockUpdateS2CPacket : public Packet {
public:
    int blockX = 0;
    int blockY = 0;
    int blockZ = 0;
    int blockState = 0; // Block state ID
    // world::Dimension ordinal — stale updates from the previous dimension
    // are dropped client-side.
    int dimension = 0;

    int getId() const override { return 0x0B; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
