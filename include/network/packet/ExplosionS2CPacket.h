#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Explosion packet (server to client).
 * Mirrors net.minecraft.network.packet.s2c.play.ExplosionS2CPacket;
 * playerVelocity is added to the client's own velocity (blocks/tick).
 */
class ExplosionS2CPacket final : public Packet {
public:
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float radius = 0.0f;
    float playerVelocityX = 0.0f;
    float playerVelocityY = 0.0f;
    float playerVelocityZ = 0.0f;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x1C; }
};

} // namespace network::packet::s2c::play
