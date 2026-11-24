#include "network/packet/RemotePlayerSpawnS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void RemotePlayerSpawnS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
    x = buf.readDouble();
    y = buf.readDouble();
    z = buf.readDouble();
    yaw = buf.readFloat();
    pitch = buf.readFloat();
    dimension = buf.readVarInt();
}

void RemotePlayerSpawnS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(entityId);
    buf.writeDouble(x);
    buf.writeDouble(y);
    buf.writeDouble(z);
    buf.writeFloat(yaw);
    buf.writeFloat(pitch);
    buf.writeVarInt(dimension);
}

} // namespace network::packet::s2c::play
