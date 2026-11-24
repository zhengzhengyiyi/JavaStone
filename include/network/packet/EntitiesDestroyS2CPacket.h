#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <vector>

namespace network::packet::s2c::play {

/**
 * Entities Destroy packet (server to client). Produced by the Java translator
 * for Java's EntitiesDestroyS2CPacket (0x37).
 */
class EntitiesDestroyS2CPacket : public Packet {
public:
    std::vector<int> entityIds;

    int getId() const override { return 0x37; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
