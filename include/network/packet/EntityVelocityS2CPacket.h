#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Entity Velocity Update packet (server to client).
 * Mirrors net.minecraft.network.packet.s2c.play.EntityVelocityUpdateS2CPacket;
 * velocity components are blocks/tick after the /8000 wire scaling.
 */
class EntityVelocityS2CPacket final : public Packet {
public:
    std::int32_t entityId = 0;
    double velocityX = 0.0;
    double velocityY = 0.0;
    double velocityZ = 0.0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x45; }
};

} // namespace network::packet::s2c::play
