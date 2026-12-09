#pragma once

#include "network/Packet.h"

namespace network::packet::s2c::play {

/**
 * PlayerKnockbackS2CPacket (server to client) — private-protocol packet
 * carrying Java LivingEntity.takeKnockback semantics for the local
 * player: xMovement/zMovement is the attacker-minus-victim delta that
 * Java's damage() passes in (jittered when degenerate), speed is the
 * knockback strength (0.4 for the base hit). The client applies the
 * exact takeKnockback velocity math with its own simulated velocity.
 */
class PlayerKnockbackS2CPacket final : public Packet {
public:
    double xMovement = 0.0;
    double zMovement = 0.0;
    float speed = 0.4f;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x94; }
};

} // namespace network::packet::s2c::play
