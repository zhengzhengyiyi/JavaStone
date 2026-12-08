#include "network/packet/CraftResultC2SPacket.h"
#include "network/PacketByteBuf.h"

namespace network::packet::c2s::play {

void CraftResultC2SPacket::read(PacketByteBuf& buf) {
    carried.item = buf.readVarInt();
    carried.count = buf.readVarInt();
    carried.damage = buf.readVarInt();
    recipeId = buf.readString();
}

void CraftResultC2SPacket::write(PacketByteBuf& buf) const {
    buf.writeVarInt(carried.item);
    buf.writeVarInt(carried.count);
    buf.writeVarInt(carried.damage);
    buf.writeString(recipeId);
}

} // namespace network::packet::c2s::play
