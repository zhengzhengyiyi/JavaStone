#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Experience Bar Update packet (server to client)
 * Following Java's ExperienceBarUpdateS2CPacket
 */
class ExperienceBarUpdateS2CPacket : public Packet {
public:
    float barProgress = 0.0f;
    int experienceLevel = 0;
    int totalExperience = 0;

    int getId() const override { return 0x47; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
