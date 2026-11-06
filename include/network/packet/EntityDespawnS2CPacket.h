#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Entity Despawn packet (server to client)
 * Private C++ extension: tells the client an entity ID no longer exists
 * server-side (died or left the server's active radius).
 */
class EntityDespawnS2CPacket : public Packet {
public:
    int entityId = 0;

    int getId() const override { return 0x7F; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
