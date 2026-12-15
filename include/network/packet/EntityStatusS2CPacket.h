#pragma once

#include "network/Packet.h"

#include <cstdint>

namespace network::packet::s2c::play {

/**
 * Entity Status packet (server to client).
 * Mirrors net.minecraft.network.packet.s2c.play.EntityStatusS2CPacket;
 * status is the raw entity-event byte (2/33/36/37/44 = hurt flash).
 */
class EntityStatusS2CPacket final : public Packet {
public:
    std::int32_t entityId = 0;
    std::uint8_t status = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x1B; }
    // Java CombatEventS2CPacket.isWritingErrorSkippable: only ENTITY_DIED (3).
    bool isWritingErrorSkippable() const override { return status == 3; }
};

} // namespace network::packet::s2c::play
