#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Dropped Item Spawn packet (server to client)
 * Private C++ extension mirroring Java's ItemSpawnS2CPacket for dropped
 * item entities produced by block/entity loot tables.
 */
class DroppedItemSpawnS2CPacket : public Packet {
public:
    int entityId = 0;
    int itemId = 0;
    int count = 1;
    double x = 0;
    double y = 0;
    double z = 0;
    // world::Dimension ordinal — stale spawns are dropped client-side.
    int dimension = 0;

    int getId() const override { return 0x49; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
