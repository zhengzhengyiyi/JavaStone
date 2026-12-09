#pragma once

#include "network/Packet.h"

#include <cstdint>
#include <vector>

namespace network::packet::s2c::play {

/**
 * SetPassengersS2CPacket (server to client) — private-protocol packet
 * carrying Java's EntityPassengersS2CPacket semantics for the local
 * player: vehicleId is the entity the player is riding (-1 = dismounted),
 * passengerIds lists the vehicle's riders (empty when vehicleId < 0).
 */
class SetPassengersS2CPacket final : public Packet {
public:
    std::int32_t vehicleId = -1;
    std::vector<std::int32_t> passengerIds;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x93; }
};

} // namespace network::packet::s2c::play
