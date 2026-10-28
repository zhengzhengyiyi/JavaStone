#include "network/packet/TeleportEntityS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void EntityPositionS2CPacket::read(PacketByteBuf& buf) {
    // Following Java's EntityPositionS2CPacket
    id = buf.readVarInt();
    x = buf.readDouble();
    y = buf.readDouble();
    z = buf.readDouble();
    yaw = buf.readByte();
    pitch = buf.readByte();
    onGround = buf.readBoolean();
}

void EntityPositionS2CPacket::write(PacketByteBuf& buf) const {
    // Following Java's EntityPositionS2CPacket
    buf.writeVarInt(id);
    buf.writeDouble(x);
    buf.writeDouble(y);
    buf.writeDouble(z);
    buf.writeByte(yaw);
    buf.writeByte(pitch);
    buf.writeBoolean(onGround);
}

} // namespace network::packet::s2c::play
