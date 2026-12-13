#include "network/packet/ExperienceOrbSpawnS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ExperienceOrbSpawnS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
    x = buf.readDouble();
    y = buf.readDouble();
    z = buf.readDouble();
    xpValue = buf.readShort();
}

void ExperienceOrbSpawnS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(entityId);
    buf.writeDouble(x);
    buf.writeDouble(y);
    buf.writeDouble(z);
    buf.writeShort(static_cast<std::int16_t>(xpValue));
}

} // namespace network::packet::s2c::play
