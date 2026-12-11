#include "network/packet/TeleportEntityS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void EntityPositionS2CPacket::read(PacketByteBuf& buf) {
    // Following Java's EntityPositionS2CPacket
    id = buf.readVarInt();
    x = buf.readDouble();
    y = buf.readDouble();
    z = buf.readDouble();
    yaw = buf.readFloat();
    pitch = buf.readFloat();
    onGround = buf.readBoolean();
    swell = buf.readFloat();
}

void EntityPositionS2CPacket::write(PacketByteBuf& buf) const {
    // Following Java's EntityPositionS2CPacket
    buf.writeVarInt(id);
    buf.writeDouble(x);
    buf.writeDouble(y);
    buf.writeDouble(z);
    buf.writeFloat(yaw);
    buf.writeFloat(pitch);
    buf.writeBoolean(onGround);
    buf.writeFloat(swell);
}

} // namespace network::packet::s2c::play
