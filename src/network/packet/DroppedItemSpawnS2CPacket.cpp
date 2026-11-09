#include "network/packet/DroppedItemSpawnS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void DroppedItemSpawnS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
    itemId = buf.readVarInt();
    count = buf.readVarInt();
    x = buf.readDouble();
    y = buf.readDouble();
    z = buf.readDouble();
    dimension = buf.readVarInt();
}

void DroppedItemSpawnS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(entityId);
    buf.writeVarInt(itemId);
    buf.writeVarInt(count);
    buf.writeDouble(x);
    buf.writeDouble(y);
    buf.writeDouble(z);
    buf.writeVarInt(dimension);
}

} // namespace network::packet::s2c::play
