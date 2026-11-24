#include "network/packet/CraftingCursorS2CPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::s2c::play {

void CraftingCursorS2CPacket::read(PacketByteBuf& buf) {
    carried.item = buf.readVarInt();
    carried.count = buf.readVarInt();
    carried.damage = buf.readVarInt();
}

void CraftingCursorS2CPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(carried.item);
    buf.writeVarInt(carried.count);
    buf.writeVarInt(carried.damage);
}

} // namespace network::packet::s2c::play
