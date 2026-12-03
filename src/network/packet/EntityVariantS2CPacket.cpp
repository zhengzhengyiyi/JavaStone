#include "network/packet/EntityVariantS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void EntityVariantS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readInt();
    variant = buf.readString(64);
}

void EntityVariantS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeInt(entityId);
    buf.writeString(variant, 64);
}

} // namespace network::packet::s2c::play
