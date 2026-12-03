#include "network/packet/ItemFrameUpdateS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void ItemFrameUpdateS2CPacket::read(PacketByteBuf& buf) {
    entityId = buf.readVarInt();
    itemId = buf.readVarInt();
    count = buf.readVarInt();
    mapId = buf.readVarInt();
    rotation = buf.readVarInt();
}

void ItemFrameUpdateS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(entityId);
    buf.writeVarInt(itemId);
    buf.writeVarInt(count);
    buf.writeVarInt(mapId);
    buf.writeVarInt(rotation);
}

} // namespace network::packet::s2c::play
