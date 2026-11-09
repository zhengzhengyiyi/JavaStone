#pragma once

#include "network/Packet.h"
#include "network/Packets.h"

#include <cstdint>
#include <vector>

namespace network::packet::s2c::play {

/**
 * Server-to-client chunk data packet
 * Mirrors net.minecraft.network.packet.s2c.play.ChunkDataS2CPacket
 * Simplified version without NBT support
 */
class ChunkDataS2CPacket final : public Packet {
public:
    std::int32_t chunkX = 0;
    std::int32_t chunkZ = 0;
    bool isFullChunk = false;
    std::int32_t verticalStripBitmask = 0;
    std::vector<std::uint8_t> data;
    std::vector<std::uint8_t> biomes;

    // Direct block access for simplified C++ implementation
    std::vector<std::uint16_t> blocks;
    // world::Dimension ordinal (0=overworld, 1=nether) — lets the client
    // drop stale chunks generated for the previous dimension.
    std::uint8_t dimension = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x21; }
};

} // namespace network::packet::s2c::play
