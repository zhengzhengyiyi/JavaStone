#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <string>
#include <vector>

namespace network::packet::s2c::play {

/**
 * Particle effect packet (server to client).
 * Mirrors net.minecraft.network.packet.s2c.play.ParticleS2CPacket (1.16.1):
 * particleType is the vanilla ParticleTypes registry index written as a
 * raw int; parameters are appended last and depend on the type id
 * (3/23 block state varint, 14 dust rgb+scale floats, 34 item varint+byte).
 * Java writes x/y/z as doubles and item stacks with full NBT; the remote
 * -java path decodes those fields in JavaClientTranslator instead.
 */
class ParticleS2CPacket final : public Packet {
public:
    // Type-specific parameter payload, decoded per particleType.
    struct Params {
        std::int32_t blockStateId = -1; // types 3 (block) / 23 (falling_dust)
        float dustR = 1.0f, dustG = 1.0f, dustB = 1.0f, dustScale = 1.0f; // type 14
        std::int32_t itemId = -1;       // type 34 (item)
        std::int32_t itemCount = 1;
    };

    std::int32_t particleType = 0;
    bool longDistance = false;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float offsetX = 0.0f, offsetY = 0.0f, offsetZ = 0.0f;
    float speed = 0.0f;
    std::int32_t count = 0;
    Params params;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x23; }
};

} // namespace network::packet::s2c::play
