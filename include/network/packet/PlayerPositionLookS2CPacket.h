#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Server-to-client player position and look correction packet
 * Mirrors net.minecraft.network.packet.s2c.play.PlayerPositionLookS2CPacket
 */
class PlayerPositionLookS2CPacket final : public Packet {
public:
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    float yaw = 0.0f;
    float pitch = 0.0f;
    std::uint8_t flags = 0;
    std::int32_t teleportId = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x32; }
};

} // namespace network::packet::s2c::play
