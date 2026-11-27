#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Entity Set Head Yaw packet (server to client).
 * Mirrors net.minecraft.network.packet.s2c.play.EntitySetHeadYawS2CPacket;
 * headYaw is the look direction in degrees (byte * 360 / 256).
 */
class EntitySetHeadYawS2CPacket final : public Packet {
public:
    std::int32_t entityId = 0;
    float headYaw = 0.0f;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x3B; }
};

} // namespace network::packet::s2c::play
