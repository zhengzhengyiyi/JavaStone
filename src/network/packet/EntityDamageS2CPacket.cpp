#include "network/packet/EntityDamageS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void EntityDamageS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
    health = buf.readFloat();
    dead = buf.readBoolean();
    x = buf.readDouble();
    y = buf.readDouble();
    z = buf.readDouble();
    velocityX = buf.readDouble();
    velocityY = buf.readDouble();
    velocityZ = buf.readDouble();
    critical = buf.readBoolean();
    strong = buf.readBoolean();
    sprintKnockback = buf.readBoolean();
    sweep = buf.readBoolean();
    damage = buf.readFloat();
    fireTicks = buf.readVarInt();
}

void EntityDamageS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(entityId);
    buf.writeFloat(health);
    buf.writeBoolean(dead);
    buf.writeDouble(x);
    buf.writeDouble(y);
    buf.writeDouble(z);
    buf.writeDouble(velocityX);
    buf.writeDouble(velocityY);
    buf.writeDouble(velocityZ);
    buf.writeBoolean(critical);
    buf.writeBoolean(strong);
    buf.writeBoolean(sprintKnockback);
    buf.writeBoolean(sweep);
    buf.writeFloat(damage);
    buf.writeVarInt(fireTicks);
}

} // namespace network::packet::s2c::play