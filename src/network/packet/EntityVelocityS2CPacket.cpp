#include "network/packet/EntityVelocityS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void EntityVelocityS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
    velocityX = static_cast<double>(buf.readShort()) / 8000.0;
    velocityY = static_cast<double>(buf.readShort()) / 8000.0;
    velocityZ = static_cast<double>(buf.readShort()) / 8000.0;
}

void EntityVelocityS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(entityId);
    buf.writeShort(static_cast<std::int16_t>(velocityX * 8000.0));
    buf.writeShort(static_cast<std::int16_t>(velocityY * 8000.0));
    buf.writeShort(static_cast<std::int16_t>(velocityZ * 8000.0));
}

} // namespace network::packet::s2c::play
