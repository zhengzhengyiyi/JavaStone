#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * ExperienceOrbSpawnS2CPacket (server to client) — private-protocol
 * packet carrying Java's ExperienceOrbSpawnS2CPacket semantics: entityId
 * is the orb's entity id, xpValue its experience amount (drives the
 * sprite-sheet frame and pickup value). Movement reuses
 * EntityPositionS2CPacket and removal EntityDespawnS2CPacket.
 */
class ExperienceOrbSpawnS2CPacket final : public Packet {
public:
    std::int32_t entityId = 0;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    std::int32_t xpValue = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x95; }
};

} // namespace network::packet::s2c::play
