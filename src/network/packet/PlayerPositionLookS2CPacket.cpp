#include "network/packet/PlayerPositionLookS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void PlayerPositionLookS2CPacket::read(PacketByteBuf& buf) {
    x = buf.readDouble();
    y = buf.readDouble();
    z = buf.readDouble();
    yaw = buf.readFloat();
    pitch = buf.readFloat();
    flags = buf.readUnsignedByte();
    teleportId = buf.readVarInt();
}

void PlayerPositionLookS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeDouble(x);
    buf.writeDouble(y);
    buf.writeDouble(z);
    buf.writeFloat(yaw);
    buf.writeFloat(pitch);
    buf.writeUnsignedByte(flags);
    buf.writeVarInt(teleportId);
}

} // namespace network::packet::s2c::play
