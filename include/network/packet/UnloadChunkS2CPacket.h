#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Unload Chunk packet (server to client).
 * Mirrors net.minecraft.network.packet.s2c.play.UnloadChunkS2CPacket.
 */
class UnloadChunkS2CPacket final : public Packet {
public:
    std::int32_t chunkX = 0;
    std::int32_t chunkZ = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x1D; }
};

} // namespace network::packet::s2c::play
