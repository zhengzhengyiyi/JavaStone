#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>

namespace network::packet::s2c::play {

/**
 * Dimension Change packet (server to client)
 * Private C++ extension mirroring Java's PlayerRespawnS2CPacket dimension
 * field: tells the client which dimension the player is now in so it can
 * swap its world snapshot before the teleport/chunk packets arrive.
 */
class DimensionChangeS2CPacket final : public Packet {
public:
    std::string dimension;
    // Java PlayerRespawn game mode (0 survival, 1 creative, 2 adventure,
    // 3 spectator); -1 when the sender did not provide one.
    std::int32_t gameMode = -1;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x80; }
};

} // namespace network::packet::s2c::play
