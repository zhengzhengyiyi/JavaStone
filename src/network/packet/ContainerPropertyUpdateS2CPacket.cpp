#include "network/packet/ContainerPropertyUpdateS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ContainerPropertyUpdateS2CPacket::read(PacketByteBuf& buf) {
    syncId = buf.readUnsignedByte();
    propertyId = buf.readShort();
    value = buf.readShort();
}

void ContainerPropertyUpdateS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeByte(syncId);
    buf.writeShort(propertyId);
    buf.writeShort(value);
}

} // namespace network::packet::s2c::play
