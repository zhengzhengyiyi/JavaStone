#include "network/packet/PlayerKnockbackS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void PlayerKnockbackS2CPacket::read(PacketByteBuf& buf) {
    xMovement = buf.readDouble();
    zMovement = buf.readDouble();
    speed = buf.readFloat();
}

void PlayerKnockbackS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeDouble(xMovement);
    buf.writeDouble(zMovement);
    buf.writeFloat(speed);
}

} // namespace network::packet::s2c::play
