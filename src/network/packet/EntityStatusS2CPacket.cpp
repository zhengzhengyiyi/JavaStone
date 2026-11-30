#include "network/packet/EntityStatusS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void EntityStatusS2CPacket::read(PacketByteBuf& buf) {
    // Java EntityStatusS2CPacket uses a raw int for the entity id (not VarInt)
    // followed by a signed status byte.
    entityId = buf.readInt();
    status = static_cast<std::uint8_t>(buf.readByte());
}

void EntityStatusS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(entityId);
    buf.writeByte(static_cast<std::int8_t>(status));
}

} // namespace network::packet::s2c::play
