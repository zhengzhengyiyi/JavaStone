#pragma once

#include "network/Packet.h"

namespace network::packet::s2c::play {

class EntityDamageS2CPacket final : public Packet {
public:
    std::int32_t entityId = 0;
    float health = 0.0f;
    bool dead = false;
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
    double velocityX = 0.0;
    double velocityY = 0.0;
    double velocityZ = 0.0;
    bool critical = false;
    bool strong = false;
    bool sprintKnockback = false;
    bool sweep = false;
    float damage = 0.0f;
    int fireTicks = 0;

    void read(PacketByteBuf& buf) override;
    void write(PacketByteBuf& buf) const override;
    int getId() const override { return 0x7D; }
};

} // namespace network::packet::s2c::play