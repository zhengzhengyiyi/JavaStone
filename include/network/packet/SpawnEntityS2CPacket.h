#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Entity Spawn packet (server to client)
 * Following Java's EntitySpawnS2CPacket
 */
class EntitySpawnS2CPacket : public Packet {
public:
    int id = 0;
    double x = 0;
    double y = 0;
    double z = 0;
    int pitch = 0;
    int yaw = 0;
    int entityData = 0;
    // world::Dimension ordinal — stale spawns are dropped client-side.
    int dimension = 0;
    // Java EnderCrystalEntity.SHOW_BOTTOM tracked data (ender crystals
    // only): whether the base plate renders under the crystal.
    bool showBottom = true;

    int getId() const override { return 0x00; }
    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
};

} // namespace network::packet::s2c::play
