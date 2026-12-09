#include "network/packet/ExperienceOrbSpawnS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ExperienceOrbSpawnS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readInt();
    x = buf.readDouble();
    y = buf.readDouble();
    z = buf.readDouble();
    xpValue = buf.readInt();
}

void ExperienceOrbSpawnS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(entityId);
    buf.writeDouble(x);
    buf.writeDouble(y);
    buf.writeDouble(z);
    buf.writeInt(xpValue);
}

} // namespace network::packet::s2c::play
