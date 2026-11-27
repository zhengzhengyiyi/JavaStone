#include "network/packet/EntitySetHeadYawS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void EntitySetHeadYawS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
    const std::int8_t headYawByte = buf.readByte();
    headYaw = static_cast<float>(static_cast<int>(headYawByte) * 360) / 256.0f;
}

void EntitySetHeadYawS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(entityId);
    buf.writeByte(static_cast<std::int8_t>(headYaw * 256.0f / 360.0f));
}

} // namespace network::packet::s2c::play
